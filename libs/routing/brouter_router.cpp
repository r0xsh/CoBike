#include "routing/brouter_router.hpp"

#include "routing/brouter_gpx_parser.hpp"
#include "routing/checkpoints.hpp"
#include "routing/route.hpp"
#include "routing/route_surface.hpp"
#include "routing/router_delegate.hpp"
#include "routing/segment.hpp"
#include "routing/turns.hpp"

#include "routing_common/num_mwm_id.hpp"

#include "geometry/mercator.hpp"
#include "geometry/point2d.hpp"
#include "geometry/point_with_altitude.hpp"

#include "base/assert.hpp"
#include "base/logging.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

// Android-only JNI bridge to the BRouter companion app.
#ifdef __ANDROID__
#include "app/organicmaps/sdk/brouter/BRouterServiceClient.hpp"
#endif

namespace routing
{
namespace
{
// Find the hint for the segment ending at polyline point `idx + 1`. Each
// <rtept> carries an `offset` which is the trkpt (polyline point) index of the
// maneuver.
// With exact=true the hint must land exactly on the segment end (offset ==
// segEnd): the turn belongs to the segment arriving at the junction, and its
// index is the junction itself.
// With exact=false the nearest hint is returned; used for road-name
// propagation, which tolerates offset drift.
TurnHint const * FindHintForSegment(std::vector<TurnHint> const & hints, int idx, bool exact)
{
  if (hints.empty())
    return nullptr;
  int const segEnd = idx + 1;
  if (exact)
  {
    for (auto const & h : hints)
    {
      if (h.offset == segEnd)
        return &h;
    }
    return nullptr;
  }
  TurnHint const * best = &hints.front();
  int bestDelta = std::abs(hints.front().offset - segEnd);
  for (auto const & h : hints)
  {
    int const d = std::abs(h.offset - segEnd);
    if (d < bestDelta)
    {
      bestDelta = d;
      best = &h;
    }
  }
  return best;
}

// Build the TurnItem for the segment starting at `points[idx]`.
// `pointIndex` is the polyline point index (segment idx + 1).
turns::TurnItem BuildTurnItem(int idx, std::vector<TurnHint> const & hints, uint32_t pointIndex)
{
  TurnHint const * h = FindHintForSegment(hints, idx, true /* exact */);
  if (h == nullptr)
    return turns::TurnItem(pointIndex, turns::CarDirection::None);
  // Mode 9 voicehints carry no turn angle; direction comes from the turn code.
  // Roundabout entries keep the BRouter exit number so guidance can say
  // "take the N-th exit" and the banner can show it before the entry.
  return turns::TurnItem(pointIndex, BrouterTurnToCarDirection(h->turnCode, 0.0),
                         BrouterTurnExitNumber(h->turnCode));
}

// BRouter attaches a roundabout hint to the ENTRY junction (its
// VoiceHintProcessor walks the track backwards) and gives no hint at the exit.
// The standard bicycle router pairs every `EnterRoundAbout` with a
// `LeaveRoundAbout`, which the turn list and TTS rely on to say "take the Nth
// exit". Add the missing exit turn where the track leaves the roundabout.
// |onRoundabout| tells for every segment whether its way is a roundabout.
// Other turns are never changed. When the way tags don't show the exit, the
// entry stays alone and still carries the exit number.
void AddRoundaboutExits(std::vector<RouteSegment> & segments, std::vector<bool> const & onRoundabout)
{
  using routing::turns::CarDirection;
  using routing::turns::TurnItem;

  CHECK_EQUAL(segments.size(), onRoundabout.size(), ());
  for (size_t i = 0; i < segments.size(); ++i)
  {
    if (segments[i].GetTurn().m_turn != CarDirection::EnterRoundAbout)
      continue;

    size_t exitIdx = i;
    while (exitIdx + 1 < segments.size() && onRoundabout[exitIdx + 1])
      ++exitIdx;

    // The last segment already has the ReachedYourDestination turn.
    if (exitIdx == i || !segments[exitIdx].GetTurn().IsTurnNone())
      continue;

    segments[exitIdx].SetTurn(TurnItem(segments[exitIdx].GetTurn().m_index, CarDirection::LeaveRoundAbout,
                                       segments[i].GetTurn().m_exitNum));
  }
}

std::vector<Route> BuildRoutes(std::vector<BrouterTrack> const & tracks, Checkpoints const & checkpoints)
{
  // The tracks start at the last passed checkpoint, see CalculateRoutes().
  size_t const passedIdx = checkpoints.GetPassedIdx();
  std::vector<m2::PointD> const & points = checkpoints.GetPoints();
  std::vector<m2::PointD> const stops(points.begin() + passedIdx + 1, points.end() - 1);

  std::vector<Route> routes;
  routes.reserve(tracks.size());
  uint64_t routeId = 1;
  Segment const segment(kFakeNumMwmId, 0, 0, false);

  for (auto const & trackData : tracks)
  {
    auto const & track = trackData.points;
    std::vector<TurnHint> const & hints = trackData.hints;
    std::vector<geometry::Altitude> const & trackAlts = trackData.altitudes;
    std::vector<WayTagsRun> const & wayTagRuns = trackData.wayTagRuns;
    if (track.size() < 2)
      continue;
    std::vector<size_t> const stopIdxs = FindStopIndexes(trackData, stops);
    if (stopIdxs.size() != stops.size())
    {
      LOG(LWARNING, ("BRouterRouter: can't split a track of", track.size(), "points at", stops.size(), "stops"));
      continue;
    }
    auto const safeAlt = [](geometry::Altitude a) {
      return a == geometry::kInvalidAltitude ? geometry::kDefaultAltitudeMeters : a;
    };
    auto const toPointWAIdx = [&safeAlt, &trackAlts](m2::PointD const & p, size_t idx) {
      return geometry::PointWithAltitude(
          p, (idx < trackAlts.size()) ? safeAlt(trackAlts[idx]) : geometry::kDefaultAltitudeMeters);
    };
    Route route(BRouterRouter::kBRouterName, routeId);

    std::vector<RouteSegment> routeSegments;
    routeSegments.reserve(track.size() - 1);
    std::vector<double> times = BuildCumulativeTimes(trackData);

    // Accumulate per-surface distances while building the segments. BRouter
    // attaches the way tags to the point the way ends at, so segment i
    // (points i -> i + 1) inherits the tags carried by point i + 1.
    SurfaceStats surfaceStats;
    std::vector<bool> onRoundabout;
    onRoundabout.reserve(track.size() - 1);
    double distFromBeginningMerc = 0.0;
    for (size_t i = 0; i < track.size() - 1; ++i)
    {
      // m_index is the polyline point index that this turn applies to, which
      // is the end of segment i (i.e. point i + 1).
      uint32_t const pointIndex = static_cast<uint32_t>(i) + 1u;
      turns::TurnItem turn = BuildTurnItem(static_cast<int>(i), hints, pointIndex);
      if (i == track.size() - 2)
        turn = turns::TurnItem(pointIndex, turns::CarDirection::ReachedYourDestination);
      // The junction of a segment is its end, i.e. point i + 1.
      geometry::PointWithAltitude const junction = toPointWAIdx(track[i + 1], i + 1);
      RouteSegment::RoadNameInfo roadNameInfo;
      // Propagate BRouter street name / ref / dest when present (nearest hint
      // tolerates small offset drift from BRouter).
      if (TurnHint const * best = FindHintForSegment(hints, static_cast<int>(i), false /* exact */))
      {
        roadNameInfo.m_name = best->streetName;
        roadNameInfo.m_ref = best->ref;
        roadNameInfo.m_destination = best->destination;
      }
      routeSegments.emplace_back(segment, turn, junction, roadNameInfo);

      std::string const * wayTags = WayTagsAt(wayTagRuns, i + 1);
      RouteSurface const surface = SurfaceFromWayTags(wayTags ? *wayTags : std::string{});
      routeSegments.back().SetSurface(surface);
      onRoundabout.push_back(wayTags && IsRoundaboutWay(*wayTags));
      double const segDistM = mercator::DistanceOnEarth(track[i], track[i + 1]);
      surfaceStats.m_distanceM[static_cast<size_t>(surface)] += segDistM;
      surfaceStats.m_totalM += segDistM;

      // FillSegmentInfo() is not used here: it measures between junctions, so
      // it would leave out the first segment.
      distFromBeginningMerc += track[i].Length(track[i + 1]);
      routeSegments.back().SetDistancesAndTime(surfaceStats.m_totalM, distFromBeginningMerc, times[i]);
    }
    AddRoundaboutExits(routeSegments, onRoundabout);

    std::vector<Route::SubrouteAttrs> subroutes;
    subroutes.reserve(checkpoints.GetNumSubroutes());
    // RoutingSession expects one subroute per leg, counted from the original
    // start: legs which are already passed stay as empty subroutes.
    auto const startAltitude = toPointWAIdx(track.front(), 0).GetAltitude();
    for (size_t i = 0; i < passedIdx; ++i)
    {
      subroutes.emplace_back(geometry::PointWithAltitude(points[i], startAltitude),
                             geometry::PointWithAltitude(points[i + 1], startAltitude), 0 /* beginSegmentIdx */,
                             0 /* endSegmentIdx */);
    }
    size_t legBegin = 0;
    auto const addLeg = [&](size_t legEnd)
    {
      subroutes.emplace_back(toPointWAIdx(track[legBegin], legBegin), toPointWAIdx(track[legEnd], legEnd), legBegin,
                             legEnd);
      legBegin = legEnd;
    };
    for (size_t const idx : stopIdxs)
      addLeg(idx);
    addLeg(track.size() - 1);

    route.SetRouteSegments(std::move(routeSegments));
    // The segments have no mwm feature, but the track follows real roads.
    route.MakeFakeSegmentsMatchable();
    route.SetCurrentSubrouteIdx(passedIdx);
    route.SetSubroteAttrs(std::move(subroutes));
    route.SetGeometry(track.begin(), track.end());
    route.SetSurfaceStats(std::move(surfaceStats));
    routes.push_back(std::move(route));
    ++routeId;
  }
  return routes;
}
}  // namespace

BRouterRouter::BRouterRouter() = default;
BRouterRouter::~BRouterRouter() = default;

RouterResultCode BRouterRouter::CalculateRoute(Checkpoints const & checkpoints,
                                               m2::PointD const & startDirection, bool adjust,
                                               RouterDelegate const & delegate, Route & route)
{
  std::vector<Route> routes;
  auto const code = CalculateRoutes(checkpoints, startDirection, adjust, delegate, routes);
  if (code == RouterResultCode::NoError)
    route = std::move(routes.front());
  return code;
}

RouterResultCode BRouterRouter::CalculateRoutes(Checkpoints const & checkpoints,
                                                m2::PointD const & /*startDirection*/, bool adjust,
                                                RouterDelegate const & delegate, std::vector<Route> & routes)
{
  routes.clear();
  if (checkpoints.IsFinished())
    return RouterResultCode::RouteNotFound;
  // Stops which are already passed must not be visited again: start from the
  // last passed checkpoint, which is the current position when rerouting.
  std::vector<m2::PointD> const points(checkpoints.GetPoints().begin() + checkpoints.GetPassedIdx(),
                                       checkpoints.GetPoints().end());

  std::vector<double> lats;
  std::vector<double> lons;
  lats.reserve(points.size());
  lons.reserve(points.size());
  for (auto const & pt : points)
  {
    ms::LatLon const ll = mercator::ToLatLon(pt);
    lats.push_back(ll.m_lat);
    lons.push_back(ll.m_lon);
  }

  std::vector<BrouterTrack> tracks;
#ifdef __ANDROID__
  // Alternatives are only offered while planning. |adjust| is set when the user
  // left the route during navigation: fetch just the new route, without delay.
  int const maxRoutes = adjust ? 1 : kMaxRoutes;
  // One bind cycle fetches all alternatives (Java side iterates
  // the BRouter alternative indexes and stops on the first failure). Each
  // mode 9 document carries per-point way tags and, via the injected
  // profile:showspeed variable, a per-point <brouter:speed> that yields
  // exact per-alternative route times (the <brouter:info> metadata total is
  // shared by all alternatives and thus not per-route).
  std::vector<std::string> const gpxList =
      jni::BRouterCalculateRoutes(lats, lons, maxRoutes, delegate.GetCancellable());
  for (auto const & gpx : gpxList)
  {
    if (delegate.IsCancelled())
      break;

    BrouterTrack track = ParseGpxResponse(gpx);
    if (track.points.size() < 2)
    {
      // BRouter returns a plain text message instead of a GPX when it fails.
      LOG(LWARNING, ("BRouterRouter: no track in the response:", gpx.substr(0, 200)));
      break;
    }

    bool const duplicate = std::any_of(
        tracks.begin(), tracks.end(),
        [&](auto const & existing) { return existing.points == track.points; });
    if (duplicate)
      break;  // BRouter returned the same path for this altIdx; nothing more to fetch

    tracks.push_back(std::move(track));
  }
#else
  LOG(LWARNING, ("BRouterRouter: BRouter is Android-only; returning no route"));
#endif

  if (delegate.IsCancelled())
    return RouterResultCode::Cancelled;

  routes = BuildRoutes(tracks, checkpoints);
  if (routes.empty())
  {
    LOG(LWARNING, ("BRouterRouter: no routes returned by BRouter service"));
    return RouterResultCode::RouteNotFound;
  }

  LOG(LINFO, ("BRouterRouter: produced ", routes.size(), " alternative route(s)"));
  return RouterResultCode::NoError;
}

bool BRouterRouter::FindClosestProjectionToRoad(m2::PointD const & /*point*/, m2::PointD const & /*direction*/,
                                                double /*radius*/, EdgeProj & /*proj*/)
{
  return false;
}
}  // namespace routing
