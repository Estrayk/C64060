# t.sh cycles game: run and make /tmp/c64/s.png
qemu-m68k -cpu m68040 /tmp/c64/run ../rom $1 /tmp/c64/s.ppm "/mnt/user-data/uploads/ST060/c64/top40_PRG/$2"
