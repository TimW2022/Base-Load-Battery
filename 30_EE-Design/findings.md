# few notes on the EE design

## PSU feature: constant current

To charge a LeFePo4 system the AC/DC-PSU needs to support constant-current mode.
This is no magic, but you have to select those PSUs, as most PSUs use a shut-down-and-try-later mode when max current is reached.
My big 1000W PSU from china has nominal 48V and 21A , I set this to 44V limit and 18.5A limit, so when charing, it runs on battery voltage (36~41V) with 18.5A limit and therefore delivers about 750W power.

## BMS limitation

regular battery use is charing moderately with PV source but be able to deliver peak current to consumers. So the BMS found have double or more current in feeding than in charing. I chose the smallest BMS for my battery so the charing is limited to 25A by BMS already. My 2 PSU deliver ~22.5A so we are quite close to BMS shutdown. In case I have 6kW PV overproduction in my main PV house system for 1 hours sunny peak, I could not use it with that BMS. This may effect system performance in winter time where you like to use those seldom peaks.


## FET ramp on/off

Original FET ramp was designed with ~100ms to have smooth switching.
As we have maximal system numbers of 9A and 42V for the inverters, the maximum FET values for voltage/current/total-heat-dissipation are in save distance.
But it turned out the the soft switch is on the border of the FETs dynamic safe-operation-area and I lost a few FETs during switching.
I revoked the RC-combination at the gate to get ~10 ms ramp time, and FETs stay alive now.

## We need to avoid driving FET gate with cranking supply

Beside the defined ramp above, the FET needs to stay close or full open. In case of low supply voltage or unclear uC driving, FETs may get damaged.
I added with Q4/Q5 a power supply circuit to prevent driving the gate system with low voltage, it works but it does not show the clear schmidt-trigger output behavior or hysteresis I like to have. It is neither tested deeply nor validated. It surly can be designed better.

## pv grid inverter failing

I recognized sometimes the 3rd inverter is not starting up. It is not fixed to a special inverter and not always, but the inverter works again fine if he it #1 or #2 in starting. I assume it might be caused by noise on the DC input. The inverters work with a MPPT (Maximum Power Point Tracking) algo. This is designed to operate 1 single inverter on th PV cell (or set of cells). Now I drive 3 inverters parallel on a battery with 10m cable and FETs-switches etc. When I run 2 Inverters I see HF ripples on the DC line bigger then approx +/- 1V. I assume the 3rd inverter is not able to work on that noise supply.

Adding capacitors on the DC line and low-resistance circuits and harness might solve this, but I anyway will now use the 3rd inverter.

## using 2+3 devices

the use of 2 PSUs and 3 feeders was targeted as I could not find easily controllable elements, and I wanted to user COTS components for PSU and Inverters. Having a PSU which easily could be adjusted between 100W and 1000W and same for an Inverter would make the system much easier.

Moreover, thinking of "Grundlast", maybe also only 1 feeder only is fine.

## PCB lanes have too high resistance

As I use a standard PCB with thin copper layer, and not a power-pcb with thick copper layers, the high current line between FETs and contacts get (too) hot.
If running with 3 inverters on current PCB design a hand soldered wire on each power lane is recommended.

## 3 Inverter use may overheat the FET/high-current PCB section.

As the 3 FET areas are close by and we have PCB-lane heating, all sums up a lot when running with all 3 inverters.
Free airflow still might be enough to prevent damage, but deeper analysis is needed for running all 3.
I have no issues in running 1 inverter, single FET goes +25K over ambient air temp, all fine.

## The ESP12-ADC is noisy

I added lot of average and time delay to get ADC values usable as battery voltage based decisions depends on 10mV levels.
Especially the 10mV level at the 42V scale hurts in resolution.
Next design should spend external 14/16 ADC or a other solution.
A BlueTooth or RS232 connection to the BMS would be a good candidate also.

## The 45-deg connectors fail on spacing

I have chosen the 45-deg angled power connectors, but realized to late that I cannot reach the terminal screws because I am blocked by the FET heat sinks and be the relays housings.
I needed to solder the terminal on the bottom PCB side, I can screw only when PCB is dismounted, but at least I can screw.

