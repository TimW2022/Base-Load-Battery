# requirements for the embedded website

The system shall provide a small lightweight website to configure essentials.
The website shall have a header section and a few selectable tabs.

## Header-Section

The header section shall contain:

1) uptime
2) date and time
3) ram usage (heap size)
4) cpu usage
5) Operation-Mode status
6) Battery-System status
7) battery voltage (xx.x V)
8) battery level/capacity estimated (SoC in %)
9) reboot button

Below the header info line we need a selection rider for following tabs

1) WLAN
2) Boot-Log
3) Error-Log
4) Running-Log
5) Clock
6) Manual Status
7) Timer Events
8) Rule Events

## Tab WLAN

The tab shall contain:

1) WLAN status (connected to network or fallback AP)
2) (connected) WLAN name
3) reset button to clear all current WLAN wlan setting, so the auto-thing takes place again
4) manual edit/enter option of WLAN name and password

## Boot-Log

Show Log lines from BootLogLines buffer
Buffer/lines are limited as internal ram is low
Provide a refresh button for the log lines.
The max buffer line length is const, chose a proper view size so that all lines fit in.

## Error-Log

Show 2 separate line views in top and bottom for the below 2 kinds of error buffers.
Show Log lines from ErrorInitialLogLines buffer on top
Show Log lines from ErrorRollingLogLines buffer below
Provide a common refresh button for the 2 log views / log lines.
The max buffer line length is const, chose a proper view size so that all lines fit in.

## Running-Log

Show Log lines from GeneralLogLines buffer.
Provide a refresh button for the log view / log lines.
The max buffer line length is const, chose a proper view size so that all lines fit in.

## Clock

setting for using ntp (once, no, always)
manual time edit option

## Manual Status

trigger a new status with duration, acts immediately

## Timer Events

Shows the list of timer events, editable in time, action, enable-switch

## Rule Events

Empty as we do not have rules currently
