[ -f "$LIBS/libmain.so" ] || fail "This Animal Company version keeps its files somewhere else, so it can't be patched"

say "Closing Animal Company"
am force-stop --user all "$GAME" >/dev/null 2>&1

say "Copying Blooded.AC"
OWNER=$(owner "$LIBS")
LABEL=$(label "$LIBS")
put "$WORK/libBlooded.AC.so" "$LIBS/libBlooded.AC.so" "$OWNER" "$LABEL"

say "Adding the loader"
put "$WORK/libmain_original.so" "$LIBS/libmain_original.so" "$OWNER" "$LABEL"
put "$WORK/libmain.so" "$LIBS/libmain.so" "$OWNER" "$LABEL"
rm -f "$LIBS/libHamburburAC.so" "$LIBS/libSillyAC.so"
echo "done"
