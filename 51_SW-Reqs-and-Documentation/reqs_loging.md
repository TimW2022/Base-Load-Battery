# Logging Feature

The embedded system needs logging for development, debugging and extended operation monitoring.
Due to limited memory resources on the system we only can keep small log info on the embedded device.
We use the following concept:

## Pushing Log Information

We shall use a unique API call for all logging.
The logic behind the logging decides about where to push it.

## Logging targets

We have established 3 paths for logging:

1) internal memory (very limited, can only keep few relevant log infos)
2) Serial port (fire and forget transmission)
3) UDP/IP syslog streaming (fire and forget transmission)

We are not using any flash storage of the embedded device for logging.

## Internally-Memory-Stored vs Fire-and-Forget

All received log request will go to the Serial port and to the UDP-syslog in parallel.
The serial and UDP logs will need an external recording/viewer device. Otherwise they will get lost.
UDP SimpleSyslog is operational only after WLAN/IP is set up.

All received log request will processed by a small logic that fills the log-buffers in internal memory.
The internal memory log buffers will only be readable via the web-server user interface.

The limited memory reserve for keeping internal logs is intended to see very relevant topics without having an external log-viewer or recorder in place. Moreover in system-startup-phase the serial might run on wrong baud-rate and WIFI/IP setup is not ready for transmission. Those early log information would be never usable without memory logging.

## Memory-Logging Buffers

To easily organize the most relevant usage scenarios, we set up following 4 buffers:

Buf-1) internal log memory for booting phase, 1-time-filled, stops when full.
Buf-2) internal log memory for general operation, rolling, new infos overwrite old infos.
Buf-3) internal log memory for (critical) initial errors, 1-time-filled, stops when full.
Buf-4) internal log memory for (critical) recent errors after Buf-3 is full, rolling/overwriting.

Initial Buffer Planning (subject to change)

Buffer Name | Lines	x Length p.L. | Size in Bytes
BootLogLines	18 × 192  	~3600
GeneralLogLines	25 × 192    ~4800
ErrorInitialLogLines 	10 × 192  1920
ErrorRollingLogLines 	10 × 192  1920

Summup to ~12kBytes RAM

## serial-port

We should print all debugs on serial console also

## udp-syslog

UDP syslog is used to push/share system data.

Easy viewable under linux with e.g. nc -ulk 5140
