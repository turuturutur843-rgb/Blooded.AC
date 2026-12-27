say "Closing Animal Company"
am force-stop --user all "$GAME" >/dev/null 2>&1

say "Putting the game's own file back"
put "$WORK/libmain_original.so" "$LIBS/libmain.so" "$(owner "$LIBS")" "$(label "$LIBS")"

say "Removing Blooded.AC"
rm -f "$LIBS/libmain_original.so" "$LIBS/libBlooded.AC.so" "$LIBS/libHamburburAC.so" "$LIBS/libSillyAC.so"
echo "done"
