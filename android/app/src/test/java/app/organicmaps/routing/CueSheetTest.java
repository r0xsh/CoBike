package app.organicmaps.routing;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.util.Arrays;
import java.util.Collections;
import org.junit.Test;

public class CueSheetTest
{
  @Test
  public void textHasTotalAndLegDistances()
  {
    final CueSheet sheet =
        new CueSheet("A → B", "12 km · 45 min",
                     Arrays.asList(new CueSheet.Row("1.2 km", "1.2 km", "Turn right onto Rue de Brest"),
                                   new CueSheet.Row("1.5 km", "300 m", "Turn left")));
    assertEquals("A → B\n12 km · 45 min\n\n1. 1.2 km (+1.2 km) Turn right onto Rue de Brest\n"
                     + "2. 1.5 km (+300 m) Turn left\n",
                 sheet.toText());
  }

  @Test
  public void textWithoutSummary()
  {
    final CueSheet sheet =
        new CueSheet("Cue sheet", "", Collections.singletonList(new CueSheet.Row("5 m", "5 m", "Turn left")));
    assertEquals("Cue sheet\n\n1. 5 m (+5 m) Turn left\n", sheet.toText());
  }

  @Test
  public void htmlIsEscaped()
  {
    final CueSheet sheet =
        new CueSheet("Fish & Chips", "1 km",
                     Collections.singletonList(new CueSheet.Row("1 km", "1 km", "Turn onto <script>\"x\"</script>")));
    final String html = sheet.toHtml();
    assertTrue(html.contains("<h1>Fish &amp; Chips</h1>"));
    assertTrue(html.contains("Turn onto &lt;script&gt;&quot;x&quot;&lt;/script&gt;"));
    assertFalse(html.contains("<script>"));
  }
}
