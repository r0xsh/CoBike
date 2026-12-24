package app.organicmaps.routing;

import android.content.Context;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import app.organicmaps.R;
import app.organicmaps.sdk.Framework;
import app.organicmaps.sdk.routing.RouteMarkData;
import app.organicmaps.sdk.routing.RouteMarkType;
import app.organicmaps.sdk.routing.RouteStepInfo;
import app.organicmaps.sdk.util.Distance;
import app.organicmaps.sdk.util.StringUtils;
import app.organicmaps.util.Utils;
import java.util.ArrayList;
import java.util.List;

/**
 * Turn-by-turn list of the current route which can be shared as a text or printed.
 */
final class CueSheet
{
  static final class Row
  {
    /** Distance from the start of the route. */
    @NonNull
    final String total;
    /** Distance from the previous turn. */
    @NonNull
    final String leg;
    @NonNull
    final String instruction;

    Row(@NonNull String total, @NonNull String leg, @NonNull String instruction)
    {
      this.total = total;
      this.leg = leg;
      this.instruction = instruction;
    }
  }

  @NonNull
  final String title;
  @NonNull
  private final String mSummary;
  @NonNull
  private final List<Row> mRows;

  CueSheet(@NonNull String title, @NonNull String summary, @NonNull List<Row> rows)
  {
    this.title = title;
    mSummary = summary;
    mRows = rows;
  }

  @NonNull
  static CueSheet create(@NonNull Context context, @NonNull RouteStepInfo[] steps)
  {
    final List<Row> rows = new ArrayList<>(steps.length);
    double totalMeters = 0.0;
    for (RouteStepInfo step : steps)
    {
      totalMeters += step.distMeters;
      rows.add(new Row(StringUtils.nativeFormatDistance(totalMeters).toString(context),
                       StringUtils.nativeFormatDistance(step.distMeters).toString(context), instruction(step)));
    }
    return new CueSheet(routeTitle(context), routeSummary(context), rows);
  }

  @NonNull
  String toText()
  {
    final StringBuilder sb = new StringBuilder(title).append('\n');
    if (!mSummary.isEmpty())
      sb.append(mSummary).append('\n');
    sb.append('\n');
    for (int i = 0; i < mRows.size(); ++i)
    {
      final Row row = mRows.get(i);
      sb.append(i + 1).append(". ").append(row.total).append(" (+").append(row.leg).append(") ");
      sb.append(row.instruction).append('\n');
    }
    return sb.toString();
  }

  @NonNull
  String toHtml()
  {
    final StringBuilder sb = new StringBuilder();
    sb.append("<!DOCTYPE html><html><head><meta charset=\"utf-8\"><style>")
        .append("body{font-family:sans-serif;font-size:11pt;color:#000;background:#fff}")
        .append("h1{font-size:15pt;margin:0 0 4pt}p{margin:0 0 8pt}")
        .append("table{border-collapse:collapse;width:100%}tr{page-break-inside:avoid}")
        .append("td{border-bottom:1px solid #999;padding:4pt;vertical-align:top}")
        .append(".n{text-align:end;white-space:nowrap}.t{font-weight:bold}.i{width:100%}")
        .append("</style></head><body dir=\"auto\"><h1>")
        .append(escape(title))
        .append("</h1><p>")
        .append(escape(mSummary))
        .append("</p><table>");
    for (int i = 0; i < mRows.size(); ++i)
    {
      final Row row = mRows.get(i);
      sb.append("<tr><td class=\"n\">").append(i + 1);
      sb.append("</td><td class=\"n t\">").append(escape(row.total));
      sb.append("</td><td class=\"n\">+").append(escape(row.leg));
      sb.append("</td><td class=\"i\">").append(escape(row.instruction)).append("</td></tr>");
    }
    return sb.append("</table></body></html>").toString();
  }

  @NonNull
  private static String escape(@NonNull String s)
  {
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;");
  }

  @NonNull
  private static String instruction(@NonNull RouteStepInfo step)
  {
    if (step.textualInstruction != null && !step.textualInstruction.isEmpty())
      return step.textualInstruction;
    return step.toStreetName == null ? "" : step.toStreetName;
  }

  /** "Start → Finish", or just a generic title if the points have no names. */
  @NonNull
  private static String routeTitle(@NonNull Context context)
  {
    String start = null;
    String finish = null;
    final RouteMarkData[] points = Framework.nativeGetRoutePoints();
    if (points != null)
    {
      for (RouteMarkData point : points)
      {
        if (point.mPointType == RouteMarkType.Start)
          start = pointName(context, point);
        else if (point.mPointType == RouteMarkType.Finish)
          finish = pointName(context, point);
      }
    }
    if (start == null || finish == null)
      return context.getString(R.string.cue_sheet);
    return start + " → " + finish;
  }

  @Nullable
  private static String pointName(@NonNull Context context, @NonNull RouteMarkData point)
  {
    if (point.mIsMyPosition)
      return context.getString(R.string.p2p_your_location);
    return point.mTitle == null || point.mTitle.isEmpty() ? null : point.mTitle;
  }

  /** Total distance, time and ascent. */
  @NonNull
  private static String routeSummary(@NonNull Context context)
  {
    final int index = Framework.nativeGetActiveRouteIndex();
    final Distance distance = Framework.nativeGetRouteAlternativeDistance(index);
    if (distance == null)
      return "";
    String summary =
        distance.toString(context) + " · "
        + Utils.formatRoutingTime(context, Framework.nativeGetRouteAlternativeTimeSec(index),
                                  R.dimen.text_size_routing_number);
    final String ascent = Framework.nativeGetRouteAlternativeAscent(index);
    if (ascent != null)
      summary += " · ↗ " + ascent;
    return summary;
  }
}
