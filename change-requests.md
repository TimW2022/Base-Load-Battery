# CRs & Improvements for a future version

## GLB-Controller SW

### Clean the Dashboard-Web-Tab

many data/ifo pieces lands in the last days on the dashboard. this makes no sense, the dashboard should give a basic overview, maybe even draw a minimal animated system picture etc.  We need to move items to other/setting tab etc. and just present the main data (from header line) in the dashboard...

### ADC current compensation irritation

The current based voltage compensation works fine in general. But as we can not measure and just assume fixed values, especially the inverteres how needs ~5 secondes to pull full current, cause during this time strong voltage deviations that can drive batt-analytics into failure-mode. To real plan to cover this, maybe mute batt-analytics for 5 seconds after turning on an inverter....complexity rises...

### check function of duration times for manual-triggers and timer-triggers

we have no systematic tests done on the timer and duration-time handling. It works as expected, but not tested!

### log errors

we still have no errors used. do we have error scenarios, when dshll we shut down the battery-system and wait for manual re-activation ?

### check charge & discharge counter with reality

currently we really count the blank estimated charge and discharge current, and this is already very consistent with the BMS information.
We see sometimes a drift of 2~4% in SoC[%] between GLB-Info and BMS value, so we should add a small drop factor in doth directions.

### Influx Visualization

all influx views bridge the chart areas where no data points available with interpolation or just drawing a line/bar between the available data points. This is the intended behavior or those data systems I guess. Unfortunately my Matrix view suffers heavily from this method, as only short periods of a status are then combined with the last time that status occurred, e.g. 24 hours ago. So my simple matrix view is very limited to represent nicely the status my system/battery runs through. A fix is needed for this visualization.

### lade/entlade endpunkte in flash

We set 10~90 ragne, but somtimes we like to run the battery also to 0% and 100%.
We need a feature to drive to those cornerpoints sometimes

### auto-compensation vom SoC% am ende der lagekurven

Coloumb counting works very well, but it drifts away and batt total storage capacity might change over time.
So we need to adjust the SoC and only times to do so is when reaching extreme low or high voltage.
We need a feature concept to use those areas the re-align the SoC or even determine  the total capacity...
