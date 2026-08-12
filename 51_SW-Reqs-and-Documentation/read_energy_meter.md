# Info about Shelly EM

Shelly 3EM with fixed IP address , e.g. 192.168.123.123

http://192.168.123.123/ --> web-ui for setup
http://192.168.123.123/status  --> get much info including all 3 power levels
http://192.168.123.123/emeter/0 , works, will deliver total power to grid (in/out)
http://192.168.123.123/emeter/1 , works, will deliver power output of the grid inverter section
http://192.168.123.123/emeter/2 , works, will deliver power input to the PSU charging units
http://192.168.123.123/emeter/3 , not found as we only have 3 channels, not 4
http://192.168.123.123/rpc/EM.GetStatus?id=0   (Gen2/3) --> "not found" does not work on my shelly
(The shelly 3EM is probably Gen1-Version)

Example for 1 channel answer in Browser: 
{"power":0.00,"pf":0.00,"current":0.01,"voltage":0.09,"is_valid":true,"total":0.0,"total_returned":0.0}

Example (partial) for status answer in Browser: 
{"wifi_sta":{"connected":true,"ssid":"PWW1-Mesh","ip":"192.168.123.123","rssi":-38},"cloud":{"enab....

Program Flow Plan / Overview:

* read power levels for all 3 channels and store values in 3 global string variables for website and for logging.
* prepare a guidance value for the controller logic based only on the inverter power level.

Wiring Note:

See also wiring sketch for understanding.
In my test setup i have my 3 feeding-inverter together with 3 real PV-cell inverters in same circuit, so when GLB is charging and the feeding inverters are not supplied, the channel power value is the PV power from my garage-roof, this I ise as guide-level to limit charging only to own PV generation and to to buy power from the grid for charging. Below levels of 0..2800W is pure PV generation meaning (in fact I reach hardly 1000W as all cells are partly shadowed).

Details:

1. The guidance value is a mean value over a time of 1~10 min integrated. As the control logic may react on
this values, a change shall have this long time to prevent too much toggling. the guidance value is shall be
a global integer variable as follows:

Inverter_Guidance_Level = -1 : no valid inverter power value is available currently
Inverter_Guidance_Level = 0 : the inverter group has no meaningful power delivery currently
Inverter_Guidance_Level = 1..2800 : the inverter group delivers a mean power level of 1..2800W to the grid

2. In case we have no valid IP-addr for the Shelly 3EM, return "na" for the 3 channel stings
3. In case we have no valid IP-addr for the Shelly 3EM, return -1 for the guidance value
4. The Shelly shall be polled all 10s for the current power levels of all 3 channels
5. In case Shelly does not respond or any other network error occurs, return "na" for the affected channel(s)
6. Process the guidance-value based on ip-response and power value.
6a. we use a tick-counter of 6~60 ticks (1 tick = 10s) to process the results over 1~10min.
6b. we count the number of failed ip response during this period
6c. we count the number of valid power values during this period
6d. we sum up the valid power values during this period
6e. At the end of the tick-period we judge the guidance value as follows:
6e1. if the number of failed ip responses is >= 3, we set the guidance value to -1, as we have no valid data
6e2. otherwise set the guidance value to the mean power value as sum of valid power values / number of valid power values, rounded to integer
7. exit/is recalled from step4 in next cycle

In the controller logic the guidance value will be used to select the charging level
in case we only want to charge when PV Inverters deliver enough power.
