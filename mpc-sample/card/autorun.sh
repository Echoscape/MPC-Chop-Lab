#!/bin/sh
# Chop Lab for MPC Sample. Firmware 1.4 with Developer Mode on finds this file at the top of the microSD card and asks
# whether to run it. It only hands over to autorun/autorun.sh. (SampleBoot starts that one by itself.)
HERE=$(cd "$(dirname -- "$0")" && pwd)
exec /bin/sh "$HERE/autorun/autorun.sh" --from-stock
