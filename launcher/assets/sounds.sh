[ -d "$DATA" ] || fail "Could not find the storage of your headset"
OWNER="$APP:$(stat -c %g "$DATA")"
LABEL=$(label "$DATA")
FOLDER="$DATA"
if [ -d "$DATA/$GAME/files/BloodedVRAC" ] && [ ! -e "$DATA/$GAME/files/Blooded.AC" ]; then
    mv "$DATA/$GAME/files/BloodedVRAC" "$DATA/$GAME/files/Blooded.AC" || fail "Could not move your old menu folder"
fi
if [ -d "$DATA/$GAME/files/HamburburAC" ] && [ ! -e "$DATA/$GAME/files/Blooded.AC" ]; then
    mv "$DATA/$GAME/files/HamburburAC" "$DATA/$GAME/files/Blooded.AC" || fail "Could not move your old menu folder"
fi
for part in "$GAME" files Blooded.AC Sounds; do
    FOLDER="$FOLDER/$part"
    [ -d "$FOLDER" ] && continue
    mkdir "$FOLDER" && chown "$OWNER" "$FOLDER" && chmod 2770 "$FOLDER" && chcon "$LABEL" "$FOLDER" || fail "Could not make $FOLDER"
done

say "Putting them in the Sounds folder"
LABEL=$(label "$FOLDER")
for file in "$WORK/sounds/"*; do
    [ -f "$file" ] || fail "There are no sounds to copy"
    case "$file" in *.part) continue ;; esac
    put "$file" "$FOLDER/${file##*/}" "$OWNER" "$LABEL" 660
done
echo "done"
