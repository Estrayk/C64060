# ffilm.sh game from to: the fast way against one cycle after another
G="/mnt/user-data/uploads/ST060/c64/top40_PRG/$1.PRG"; N=$(echo "$1" | tr -dc a-zA-Z)
for k in 0 1; do qemu-m68k -cpu m68040 ${RUN:-/tmp/c64/run} /tmp/r64 film "$G" $2 $3 /tmp/film$N$k $k & done; wait
echo "== $1"; python3 film.py /tmp/film${N}0 /tmp/film${N}1 | sed -n '1,4p;$p'; rm -f /tmp/film${N}?
