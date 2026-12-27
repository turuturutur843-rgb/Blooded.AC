if cmp -s "$WORK/libmain.so" "$LIBS/libmain.so" && [ -f "$LIBS/libmain_original.so" ]; then
    echo "loader: yes"
fi
if [ -f "$LIBS/libBlooded.AC.so" ]; then
    set -- $(sha256sum "$LIBS/libBlooded.AC.so")
    echo "menu: $1"
fi
for file in "$DATA/$GAME/files/Blooded.AC/Sounds/"*; do
    [ -f "$file" ] && echo "sound: $(stat -c %s "$file") ${file##*/}"
done
echo "done"
