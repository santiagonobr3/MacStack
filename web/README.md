# MacStack

MacStack retrieves and edits the macro buttons over the board's USB CDC
interface. UART remains available for firmware logs and the serial monitor.

## Run it

From the project root, serve the app on localhost:

```sh
python3 -m http.server 8000 --directory web
```

Open <http://localhost:8000> in Chrome or Edge, connect the board's USB OTG
port, and select its USB CDC serial interface. MacStack loads the macros
automatically after connecting; choose **Load macros** to refresh the list.

Choose **Edit** on a button to name it, add, remove, or change steps using
named keys and controls. Names are saved on the board and can be up to 31
UTF-8 bytes. Use **Move up** and **Move down** to change step order; waits are
entered in seconds. **Discard changes** closes the editor without saving.
**Save to board** replaces that button's macro and persists it in the board's
NVS storage. The board confirms the save, and MacStack reads the macro and
name back to verify them.

**Remove all macros** clears every populated button and its name after
confirmation. The app verifies the cleared buttons with the board.

Mouse movement and scrolling accept values from -32767 to 32767 per axis. The
firmware sends larger values as multiple HID reports.
