[ -d "$DATA" ] || fail "Could not find the storage of your headset"
if [ -d "$DATA/$GAME/files/BloodedVRAC" ] && [ ! -e "$DATA/$GAME/files/Blooded.AC" ]; then
    mv "$DATA/$GAME/files/BloodedVRAC" "$DATA/$GAME/files/Blooded.AC" || fail "Could not move your old menu folder"
fi
if [ -d "$DATA/$GAME/files/HamburburAC" ] && [ ! -e "$DATA/$GAME/files/Blooded.AC" ]; then
    mv "$DATA/$GAME/files/HamburburAC" "$DATA/$GAME/files/Blooded.AC" || fail "Could not move your old menu folder"
fi
OWNER="$APP:$(stat -c %g "$DATA")"
LABEL=$(label "$DATA")
FOLDER="$DATA"
for part in "$GAME" files Blooded.AC unityitems; do
    FOLDER="$FOLDER/$part"
    [ -d "$FOLDER" ] && continue
    mkdir "$FOLDER" && chown "$OWNER" "$FOLDER" && chmod 2770 "$FOLDER" && chcon "$LABEL" "$FOLDER" || fail "Could not make $FOLDER"
done
say "Installing Workshop inventions"
LABEL=$(label "$FOLDER")
count=0
for file in "$WORK/inventions/"*.json; do
    [ -f "$file" ] || continue
    put "$file" "$FOLDER/${file##*/}" "$OWNER" "$LABEL" 660
    count=$((count + 1))
done
[ "$count" -gt 0 ] || fail "There are no invention JSON files to install"
echo "done"
