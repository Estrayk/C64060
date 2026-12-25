# tr.sh game from to: the first line where the fast way and the slow one are not the same
G="/mnt/user-data/uploads/ST060/c64/top40_PRG/$1.PRG"; N=$(echo "$1" | tr -dc a-zA-Z)
for k in 0 1; do TRACE=1 qemu-m68k -cpu m68040 /tmp/c64/run /tmp/r64 film "$G" $2 $3 /dev/null $k > /tmp/tr$N$k.txt & done; wait
echo "== $1"; L=$(cmp /tmp/tr${N}0.txt /tmp/tr${N}1.txt | sed 's/.*line //'); [ -n "$L" ] && { sed -n "$((L-2)),$((L+1))p" /tmp/tr${N}0.txt; echo; sed -n "$((L)),$((L+1))p" /tmp/tr${N}1.txt; }
