# Operation-Mode

## Controlling the Mode/Status

After startup or power-on, the system shall do not charge or feed automatically, it shall go to standby.
Optional Feature is a battery recover charge (to be discussed) to protect battery from under-voltage

### Option-1 : Via Webserver GUI

The user can open the website and can choose the operation modus at any time.
The selected modus will be used immediately.
In case of any mode-set collision, the last one should win/stay, as normal program flow.

A fallback time-duration needs to be set also.
After this specified time-duration, the system shall switch to modus standby, if no timer and no other control event has occurred meanwhile.

There is a duration time (fallback-time/duration) setting possible on the website

The maximum usable time should be around a full discharge at minimum feed.
On the current setup with 7kWh Capacity and 300W minimum feeding power we are around 25h.
The value can be set in minutes and hours, minimum 1 min, maximum 25h

### Option-2 : Via a Timer

The system allows time set via the website, either manual or via a internet time service.

We need to avoid a de-sync that may generate cost instead of savings; if the system charged without sunlight(at night) and feeds the grid on bright daylight from battery it runs contra-productive.

Having only a timer comes with that risk.

If system is set-up and forgotten but clock is still fine, even the season based daylight shift may cause that issue. So the timer only control should be limited to maybe max 30 days.
Then a new setup (re-activation) needs to be confirmed by the user.

Timer is 24h cyclic

There are ~15 events defining a day-time and a status and a duration

On arriving the daytime-minute of an enabled timer-event, the new status is set.

Each event has also an enabled property, unused events are set to disabled.

Switching/toggling between enabled and disabled does not modify the timer's time and status, so a few timer events set to disabled could act as a simple a preset and easily revoked, e.g. to switch across seasons.

A typical flow for a summer day may be following 9 active timer events

time | status wish
0900 | charge level 1 (200W)
1100 | charge level 2 (750W)
1300 | charge level 3 (950W)
1600 | charge level 2 (750W)
1700 | charge level 1 (200W)
1800 | charge level 0 (off)
1930 | feed level 1 (300W)
2000 | feed level 2 (600W)
2300 | feed level 1 (300W)

### Option-3 : Rules processing sunlight, power meter data and more

(not implemented yet)

There could be rules defined and activated.

The rules get time and power data and battery data as input.

The rules may be pushed/called on a cyclic basis, e.g. each minute

The rule outcome is an optional status change wish

An event based rules system might be thinkable also, but as the arduino-env with no interrupts and big single main-loop, it seems to be realized as cyclic pushed/triggered method as described above, maybe with sub-second-cycles and a trigger-like preprocessing...

The rule system is for later implementation, we start with web-ide and timers first.

The data intended to be processed may contain:

1) Time and Date
2) current sunlight value, e.g. via cloud-api
3) current PV generation, e.g. via inverter-data or shelly-power measurement
4) battery status
5) smartphone app-trigger
6) other data

We may use also protocols like MQTT, REST-API, etc. to connect to smarthome and other local PV systems
