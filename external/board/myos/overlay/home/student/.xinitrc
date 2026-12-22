#!/bin/sh
feh --bg-scale /usr/share/backgrounds/default.png &
tint2 &
(sleep 1 && myos-welcome --autostart) &
exec openbox-session
