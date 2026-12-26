#!/usr/bin/env bash
# Compare gzip encoders over identical, unmodified Linux release tar streams.
# No artifact is installed or executed. Run from this package directory.
set -euo pipefail

case "$(uname -m)" in
  x86_64) arch=x64; hash=a498c699f5ad49574c9edd3654f91543d3735cdee40ffb05b201b00abb0adfae ;;
  aarch64) arch=aarch64; hash=7f86fdfd2a7fdddda3d11de996f12702669911296a4ad41d411fb5227097dd4d ;;
  *) exit 2 ;;
esac
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
artifact="TONE3000-v0.0.14-linux-$arch.tar.gz"
curl -fsSL --retry 3 "https://github.com/tone-3000/tone3000-plugin/releases/download/v0.0.14/$artifact" -o "$work/original.gz"
echo "$hash  $work/original.gz" | sha256sum --check
gzip -dc "$work/original.gz" > "$work/stream.tar"
wc -c "$work/original.gz" "$work/stream.tar"

/usr/bin/time -f 'BUILD,%e,%U,%S,%M' blood build pack.main --release --opt 3 -o "$work/pack"
blood check
blood lint
BLOOD_NO_VERDICT_CACHE=1 blood test --release --guard
cd "$work"
echo 'backend,trial,elapsed_s,user_s,system_s,max_rss_kib,archive_bytes'
measure() {
    local backend=$1 trial=$2
    shift 2
    /usr/bin/time -f "%e,%U,%S,%M" -o timing "$@" < stream.tar > trial.gz
    gzip -dc trial.gz | cmp - stream.tar
    echo "PACK,$backend,$trial,$(cat timing),$(wc -c <trial.gz)"
}
for trial in 0 1 2 3 4 5; do
    if (( trial % 2 )); then
        measure blood "$trial" ./pack
        measure gzip "$trial" gzip -n -6
    else
        measure gzip "$trial" gzip -n -6
        measure blood "$trial" ./pack
    fi
    measure gzip-fast "$trial" gzip -n -1
done
