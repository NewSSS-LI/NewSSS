#!/usr/bin/env bash
set -euo pipefail
[[ $EUID == 0 && ($1 == a || $1 == b) ]]
pci=0000:01:00.0
base=/sys/bus/pci/devices/$pci
[[ $(cat "$base/vendor") == 0x10ee && $(cat "$base/device") == 0x7028 ]]
ctrl=("$base"/nvme/nvme*)
[[ ${#ctrl[@]} == 1 && $(xargs < "$ctrl/model") == 'Cosmos+ OpenSSD' ]]
dev=/dev/$(basename "$ctrl")n1
guard(){
 [[ -b $dev && $(lsblk -dn -o MODEL "$dev"|xargs) == 'Cosmos+ OpenSSD' ]]
 [[ $(readlink -e "$ctrl/device") == $(readlink -e "$base") ]]
 [[ $(blockdev --getsize64 "$dev") == 34359738368 ]]
 [[ $(lsblk -nr -o NAME "$dev"|wc -l) == 1 ]]
 [[ -z $(lsblk -nr -o MOUNTPOINTS "$dev"|xargs) ]]
 command -v fuser >/dev/null
 if fuser "$dev"; then exit 1; fi
}
exec 9>/run/lock/leaftl-fio-check.lock
flock -n 9 || { echo "Another fio-check is running"; exit 1; }
guard
mkdir -p /var/tmp/nocrc32
cd "$(mktemp -d /var/tmp/nocrc32/fio_$1.XXXXXXXX)"
echo "$PWD"
{ echo fw_sha256="${FW_SHA256:?set firmware SHA256}"
echo ftl=leaftl_nocrc32; echo randwrite_io_size_per_job=256m
uname -a; fio --version; lsblk -d -o NAME,MODEL,SIZE "$dev"; } >meta.txt
phase(){
 guard
 local name=$1
 shift
 echo "$(date -Is) start $name" | tee -a phases.log
 fio --name="$name" --filename="$dev" --direct=1 --ioengine=libaio --group_reporting --exitall_on_error=1 --output-format=json --output="$name.json" "$@"
 python3 - "$name" <<'PY'
import json,sys
n=sys.argv[1]
j=json.load(open(n+'.json'))['jobs']
v=j[0]['write' if n.endswith('write') else 'read']
expected=dict(seqwrite=32768,seqread=32768,randread=30720,randwrite=1536)[n]*1048576
if len(j)!=1 or j[0]['error'] or v['io_bytes']!=expected: raise SystemExit("invalid fio result")
print(n, v["io_bytes"], "bytes",round(v["bw_bytes"]/1e6,2),"MB/s",round(v["iops"],1),"IOPS")
PY
 echo "$(date -Is) done $name" | tee -a phases.log
}
if [[ $1 == a ]]; then
 phase seqwrite --rw=write --bs=128k --iodepth=4 --numjobs=1 --size=32g
 sleep 20
 phase seqread --rw=read --bs=128k --iodepth=4 --numjobs=4 --size=8g --offset_increment=8g --readonly
 sleep 20
 phase randread --rw=randread --bs=4k --iodepth=32 --numjobs=6 --size=32g --io_size=5g --readonly
else
 phase randwrite --rw=randwrite --bs=4k --iodepth=32 --numjobs=6 --size=32g --io_size=256m
fi
