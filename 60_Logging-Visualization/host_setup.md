# Logging and influx data visualization on a linux host

Logging the system debug/trace data for approx up to 7 days is a must for development.

My candidate for logging is an older Intel-NUC based smart-home server with ubuntu running 24/7 anyway. It provides already docker, telegraph, influx and grafana for my main PV system views.

The GLB data are pushed via udp-syslog broadcast into the LAN, I might consider this NUC as destination only if system settled stable later.

I spend some time to get telegraf configured properly to parse the syslog data and push it to influxDB, but i got always parsing errors, already on the standard timestamp, with just a char-position number. No way to debug this telegraph input module for me. Then I stored the incoming data with rsyslog ina file and tried telegraph file parsers; It was a hell in setting up several file and directory access right variants between file writers and the docker based telegraph input readers, using also different file access/notification modes. I failed in the end. I small python script does the job now perfectly and thinking of the many changes in log format and adaptions in parsing py scripts, the solution with telegraf would be much worse i think.

## using rsyslog daemon to collect upd-syslog data in logfile

create 2 files in '/etc/rsyslog.d' to setup the task

file '10-udp-remote.conf' content:

module(load="imudp")
input(type="imudp" port="5140" ruleset="udp_remote")

file '30-glb-forward.conf' content:

ruleset(name="udp_remote") {
    action(type="omfile" file="/var/log/glb-udp-remote.log")
    action(type="omfwd" target="172.18.0.30" port="6514" protocol="udp" template="RSYSLOG_SyslogProtocol23Format")
}

Remark: the 2nd action is relict from pushing data to docker's telegraph, not needed if y-script is used.

Start the service with new task (watch for parsing errors from your 2 new files....):
sudo systemctl restart rsyslog

## using logrotate

To keep house clean I setup logrotate cut log daily and to keep 14 days of logs only.

logrotate control file in /etc/logrotate.d

content of 'glb-udp-remote' :

/var/log/glb-udp-remote.log {
    daily
    rotate 14
    missingok
    notifempty
    compress
    delaycompress
    sharedscripts
    create 0640 syslog adm
    postrotate
        /bin/systemctl kill -s HUP rsyslog.service >/dev/null 2>&1 || true
    endscript
}


sudo logrotate -d /etc/logrotate.conf

Force a rotate to test it: sudo logrotate -f /etc/logrotate.conf

## using py script to parse growing log

The py script stays active and continuously polls the log file.
It handles the logrotate changes automatically.

The py script is added to the systemd via a 'glb-to-influx.service' file.
I use a local copy in ~ , but the file needs to be placed where system find it, also.

sudo cp /home/<<<username>>>/glb-to-influx.service /etc/systemd/system/glb-to-influx.service
sudo systemctl daemon-reload
sudo systemctl restart glb-to-influx

Remark: The script is run as root here, you might consider using an unprivileged user instead.

## view in influx GUI

whereas grafana is known as powerful visualization standard, the influx GUI provides some simpler views on it's own already. For my debugging the influx views are sufficient, so i was not using grafana at all.

A dashboard with 3 cells for Status-Changes, Energy-Meter and GLB-Batt-Voltage can easily be created. Some sample screenshots are available in folder. Here are my cell scripts:

GLB-Status, a "Mosaic" View with query:
from(bucket: "SensorsAndControl")
  |> range(start: v.timeRangeStart, stop: v.timeRangeStop)
  |> filter(fn: (r) => r["host"] == "GLB-2026-Live")
  |> filter(fn: (r) => r._measurement == "GL_Battery" and r._field == "opmode")

Energy-Meter-View, a "Graph" View with query:
from(bucket: "SensorsAndControl")
  |> range(start: v.timeRangeStart, stop: v.timeRangeStop)
  |> filter(fn: (r) => r["_measurement"] == "GL_EnergyMeter")
  |> filter(fn: (r) => r["_field"] == "charger_w" or r["_field"] == "grid_w" or r["_field"] == "guidance_w" or r["_field"] == "inverter_w")
  |> filter(fn: (r) => r["host"] == "GLB-2026-Live")
  |> aggregateWindow(every: v.windowPeriod, fn: mean, createEmpty: false)
  |> yield(name: "mean")

GLB-Batt-Voltage, a "Graph" View with query:
from(bucket: "SensorsAndControl")
  |> range(start: v.timeRangeStart, stop: v.timeRangeStop)
  |> filter(fn: (r) => r["_measurement"] == "GL_Battery")
  |> filter(fn: (r) => r["_field"] == "volt_v")
  |> filter(fn: (r) => r["host"] == "GLB-2026-Live")
  |> group(columns: ["_measurement", "_field"])
  |> aggregateWindow(every: v.windowPeriod, fn: mean, createEmpty: false)
  |> yield(name: "mean")
