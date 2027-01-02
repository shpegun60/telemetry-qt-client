# Release notes

## Not released yet

- **A Batch of more than one transfer no longer ends the program.** It was there in earlier versions too. What one had to do: put more items into the Batch than one transfer of your device takes, 32 as a rule; drag one of them from one
  transfer into another; clear the Batch and fill it again, and that two or three times. Then the program was gone, without a word, and what had not been saved with it. It was seen with the library of 1.13.0; the same lines are in every version since 1.0.0, and whether each of
  them ends by it nobody has tried.
- **A Command that the device wants confirmed is asked about first**, in the device's own words: "Run SetSpeed on Pump 3? The drive changes its speed at once." So in Details, by the button and by Ctrl+Enter, and once for a whole Batch, before it starts. **Cancel** has the keys. What
  goes at **Run** is exactly what was asked about, on the device that was named; where the Batch, the values or the device are others by then, nothing is sent, and the line says why. The firmware has to say it, with SDK 1.8.0; any other asks as it did, where the same may have run already. That button
  says *Run* now, where it said *Send again*.
- **The second press of a double click answers no question** about a Command or about a file. The question opens under the pointer, and nobody has read it yet.
- **Numbers with as many digits after the point as the device says**: 230.1 V where 230.1234 stood, in the Watchlist, the Device tree, Details, the Batch and the Plot. The tooltip, an editor, *Copy*, a recording, the Trend and every export have the whole number ([where which](../README.md#the-window)). Of a
  firmware that says nothing of it all digits stand as before.
- ***Min*, *Max* and *Mean* of the Watchlist stand under their titles.** They stood aside of them by the width of *Value*.
- **Without a board:** the emulated device shows both. `actions/SetSpeed` and `actions/Reset` ask, one with values and one without, and `power/metrology` has a voltage, a current, a power and, new, an energy with digits of their own. What you had plotted or watched of it stays.
- **A device can say that it has no room for a file, or that it does not take it just now**, with SDK 1.8.0 in its firmware. It is in words in Transfers, Problems and the Log: "Not written: there is no room on the device for a file of 64 KiB", "the device cannot do it
  just now, try again in a moment". *Write again…* is there as for any other. **Older versions of this program lose the connection by it over TCP.**
- **Values that a device pushes come more often over a serial line,** where its firmware is built with SDK 1.8.0: it agrees with this program once on which they are, and sends the numbers alone. **Give out this program first and then that firmware:** an older version of this one gets nothing pushed by
  it and asks for the values, as it does of a device that pushes none.
- **An error that a device made later than this program reports ends no connection any more:** "the device reported an error this program does not know (number 12)", of that one request.

## 1.13.0 (January 2027)

On SDK 1.7.0 (`a6e7ff1`) and UX 1.17.0 (`267d4a4`); what changed for a host is in the UX's MIGRATION.md.

- **A serial line that loses an answer now and then no longer ends the connection** (SDK 1.7.0). A reading is asked for again, and its value comes some hundred milliseconds later; what changes something in the device is sent once, as ever. Where the line loses the
  same answer three times, the header, Problems and the Log say so: "The line on COM6 loses answers: a value was asked for three times and did not arrive. A shorter or a shielded cable helps, or a lower baud rate." How many
  were lost and asked for again stands in the tip on the header's state: one in an hour is nothing, several in a minute are a cable that is too long or a rate too high for it.
- **A serial device that answers nothing any more is noticed after 10 s** while it is polled or recorded, where it took 30. So a recording looks for it sooner, and the hole in it is shorter.
- **"Pump 3 was here, 14:20"** stands at a port in the list of the serial ports: who was there last, and when it went. It never says that it is there; which board is at a port is known once it is connected. A port where the last one had no ID says nothing.
  It is known since the program was started, as Recent is.
- **Recent connections are called as their devices are now**, by the name that you gave one since as well, with the address under it. Two boards of one kind have the signs of their IDs, and the time is that of the end of the connection.
- **The Trend's list of runs says whose each is.** With the recordings of more than one device in the project the runs stand under their devices, and the newest run of each other recording is a row there: a press opens it. The button says "Today 14:20 · Pump 3". Opening a project looks at none of them, only opening the list does.
- **Which of two boards is being looked for after a break**, whose recording it is that waits, and to which one a file goes: "Looking for NUCLEO-H7S3L8 1D003F0012…3333 on COM6…". Their names alone are the same in each.
- **A project that is opened while a device is connected keeps its Modbus map at once.** It had none until the next connection, and *Device › Export Modbus Map* was grey when the device had gone.
- **An answer that the disk did not take says what it is.** When the recording had gone on by itself, closing the window showed "History could not be saved" with no word below it, *Discard* was grey, and the program did not close. Now it says of when the answer
  is, what was wrong with the disk and when the recording went on, and *Discard and close* does that. A second one is kept beside it, where it was dropped without a word, and a kept one no longer ends the recording at the next break of the connection.
- **A name that turns the text after it round is refused**, for the ID beside it read backwards (U+202E and its like). Of a device's own name such a mark is left out.
- **The window does not wait for the list of names** when another program holds its file. It stood for 45 ms once a second, for 40 s at most.

## 1.12.0 (January 2027)

On SDK 1.6.0 (`31ab705`) and UX 1.16.0 (`63bc3c0`); what changed for a host is in the UX's MIGRATION.md.

- **A name for a board that keeps none.** *Device › Rename the device…* was grey for most boards: their name is in the firmware, the same in each. Now such a one is called as you call it on this computer, by its ID, here and in every program of your own:
  in the header, the window's title, the Log and Problems. A program that is connected just then has the name from its next connection on. The dialog says before the press where the name goes: "Written into the device: every program
  sees it", or "This device keeps no name, so it stays on this computer". An empty field takes that one away again. It is there Read-only too, for it changes nothing of the device. One that does not say which one it is has no name: on
  the next board at that port it would be wrong.
- **Which of two boards this is, where you look first.** Beside a name that is only the firmware's, or that another device has too, the header has the ID for the eye: "Connected · NUCLEO-H7S3L8 1D003F0012…3333", and so has the window's title. The tip
  on it says what the device calls itself, its whole ID and where it is. In a narrow window the word "Connected" gives way first, then the name and then the sign; none of them makes the
  window wider, as a long name did until now.
- **Whose Modbus map it is, without a device.** *Device › Export Modbus Map* said "of Serial COM6 (kept in the project)", as if the port were the device. It says "of Pump 3, as it was on 27 December", or of one that does not say which one it is
  "of what was on COM6 on 27 December"; on the same day the time. "Pump 3" is also the name that you gave a board here, and of two boards of one kind without one each has its sign. The same stands in the workbook, and the file
  offered has that day in its name. Of two boards without an ID at one port the last one's map is the one that is kept.
- **The file offered for a Modbus map keeps the letters of every script:** "насос-3-modbus-2026-12-27.xlsx". Of "Насос 3" only the 3 was left.
- **"2 watched values are not on Pump 3"** has the device's name also where that comes a moment after its values; it said its address. And it is the name that the device has now.
- **Your own Qt program: what a new firmware changes for it** says before which member of a struct a new one stands, "f32, before hold", and says what to do where C++ writes the struct in braces, which still compiles then and puts its numbers into other members: "add a number for it before that of "hold"".
- **The third run that is chosen in the Trend offers all its values.** In a file with many, *+ Value* had only those of its last part, and not what was recorded before a break or a changed Watchlist; since 1.9.0. The program could also crash by it, which was seen as it ended. Your recordings are whole.
- **Two files whose names differ in capitals alone are two where the disk has two.** In a folder of Windows, or on a volume of macOS, that keeps capitals apart, opening `Settings.csv` showed the tab of `settings.csv`.
- **A file whose name the device has twice is called by its path** wherever something is said of it: "/cfg/plan.csv is part old, part new", in the questions, the Viewer, Transfers, Problems and the Log. It said "plan.csv" of both.

## 1.11.0 (January 2027)

On SDK 1.6.0 (`31ab705`) and UX 1.15.0 (`67c434c`); what changed for a host is in the UX's MIGRATION.md.

- **Writing a file to the device is the library's now**, the same in this program and in one of your own. It asks each time, as before, and says what is different by its values where it can: "limit: 21.5 on the device, 23 in your copy". [Each point, before and now](DEVICE_FILES.md#writing-to-the-device-as-the-library-has-it).
- **What the device had is kept first**, in `device versions` of its folder in the project. After a write that stopped part way there is *Put back what it had* beside *Write again*, also when the connection was lost, the device has another name by then, or another project is open.
- **After a cut the program says what the device was left with.** Once the same device is there again, known by its ID, it reads that one file and says it: your copy, as it was before, part of each, or something else. After a break the file is read again by itself only when nothing is polled or recorded; otherwise press *Check it*. Nothing is written by that.
- **Each of the ways on asks.** *Write anyway* and *Write again* on a row of Transfers, and *Try again* of a write in Problems, wrote at one press. In Problems the link says what it does now, *Write again…*, and a row has a second way where there is one.
- **What is not settled stays where you look**: in Problems, on its row in Transfers and in a line over the file in the Viewer, with its ways on. A window with the reason came once, and was gone with the connection.
- ***Earlier versions…*** in the menus of a file lists what is kept of it, as the device had it and as you wrote it; *Make it your copy* puts one back, as an edit that Undo takes away again. What your copy was until then is kept as well, where the device never had it.
- **Tried on a board:** a NUCLEO over its serial port, a write cut, the board started anew in the middle of it, no room on it, and a recording beside a write, which left no answer out. A real memory card was not tried.
- **A cell in which you type stays open when something else changes the device.** It closed in the middle of a number. Now it takes every key, and "The device holds 2500 Hz" stands under it. What you typed stands also where the device's value comes to it and goes on, and Enter leaves the cell whatever others do.
- **A break of a recording is as long as nothing came.** A device that stops answering is given up after half a minute, and the list said "1.9 s, no connection" for a hole of 34 s; after a night in which the computer slept
  and the connection was lost it said 0 s. It is counted from the last answer now, in the Trend and its list, and in recordings that you have already.
- **A device of your own on this computer:** under the address of a TCP connection there is a line that says where it is, and a link to the page that says how to make one.

## 1.10.0 (January 2027)

On SDK 1.5.0 (`419e4ce`) and UX 1.14.0 (`98ba8ff`); what changed for a host is in the UX's MIGRATION.md.

- **The time under the Trend is a clock's on the wall, also over the day the clocks change.** In a recording from 24 to 26 October 2026 the days before the change stood an hour beside the cursor.
- **A time in which nothing came is a break of a recording**, though the connection stood: the computer slept, or the program stood still. Longer than five seconds and than three readings are apart it has its band in the
  Trend and its entry in the list, *nothing came*, where a straight line stood. An answer that takes long, up to 30 s, is none: that is the pace of your device. A standstill shorter than that is not seen either when it falls
  while an answer is awaited.
- **What you typed stays yours when something else changes the device.** A Batch took the arguments typed for a Command without a word, and an edit that was not applied stood in *Details* as if it
  had been read. *Details* offers the arguments with *Put it in*, and an edit waits for the next *Read* and stands over what it brings; *Cancel* shows what the device holds. Beside it there is a way to say no, *Leave it out*: the Log has it then. So there is for what was typed before
  the connection broke off.
- ***+ Value* of the Trend finds as the Device tree does:** `metrology / harm.H3` finds `metrology/harmonics/phaseA/H3`.
- **A name typed in haste finds the nearest one, where nothing is found:** `mtrspd` lists `motor/Speed` under the word *Similar*, in every "+ Add" row, in *+ Value* of the Trend and in the command palette, and the
  Device tree offers it as a link. Enter takes none of them by itself.
- **The command palette shows first what you mean:** one or two letters find the panel that begins with them, `w` the Watchlist; then the start of a word in the name, its middle, the category, and the reason why a command
  is off. What cannot be taken back needs more letters. And typing on marks the first of what is found now.

## 1.9.0 (January 2027)

On SDK 1.5.0 (`419e4ce`) and UX 1.13.0 (`3c380b2`); what changed for a host is in the UX's MIGRATION.md.

- **A recording goes on by itself after the connection broke off.** Pull the cable and put it back: the program looks for the device, says "Looking for Pump 3 on COM6…" with
  *Stop looking* beside it, and polling and its recording go on in the same run, where every break made another one that had to be started by hand. It tries after a pause of 1, 2, 5 and
  10 seconds and of 10 from then on, only while a recording waits, and repeats no write, Command or Service. The time between stays empty, on the graph and in the
  table, with its reason.
  It is the device that counts, by its ID, not the port it is at: with another device nothing goes on, though its firmware is the same, and the Log
  says why. A device that says no ID may be the same one or not, so the line at the foot of the window asks, and nothing is recorded before you answer. After
  *Stop*, or in another project, nothing goes on. *Read once* shows the values before you answer and records nothing. [What happens when](HISTORY.md#when-the-connection-breaks-off).
- **A full disk or a backup does not end the night either.** When the disk is full or another program holds the recording's file for more than half a minute, the
  foot of the window says since when nothing is recorded and why, in plain words, and it is tried again every ten seconds: the same run goes on once the file can
  be written. That ended the recording until somebody pressed *Start*.
- **A run is one row in the Trend.** Each change of the Watchlist and each break made a row of its own, a part of the run that was looked at alone. The list has one
  row for a run now, with its breaks and why each was, and the graph and the CSV have all of it. A changed Watchlist is no break: the lines go on through it.
  *+ Value* offers every value the run ever recorded, those taken off the Watchlist since too.
- **The Trend is the library's History panel.** Any day of a long run by a press on its name under the graph, and every reading as CSV with its rows said
  beforehand: of what is in view, of the run as it is drawn, or of all its values. The list of runs says how large the file is and what a day adds.

## 1.8.0 (December 2026)

On SDK 1.5.0 (`419e4ce`) and UX 1.12.0 (`c5d03ce`); what changed for a host is in the UX's MIGRATION.md.

- **After a pulled cable you can connect to any device.** A connection that broke in the middle of a request, as a pulled cable mostly breaks it, held the program to
  that device: the others waited, grey, and "restarting the program gives the request up". *Reconnect* is still offered first; Recent and the methods are below it.
- **What was sent and not answered stands in Problems**: "Pump 3 (COM6), 14:32: control/Speed = 1500, the reply was lost; it may have been written". It was a line in the Log alone.
  Once that device, known by its ID, is back, the value is read again, the line leaves, and the Log says what the value is. A Command, a Service and the items of a Batch no
  reading can tell of: they stand until you press *Put away*, and before the same goes to that device again you are asked. Of a device without an ID nobody can say that it is
  the same one: its lines stand until you put them away or send the same again. *Details* also asks after an answer that leaves it open whether a Command ran. Nothing is sent
  again by itself. The lines end with the program.
- **Recent says whose a connection was**, by the device's own name. A device with an ID is there once, where it was last.
- **A device on a serial port that falls silent** during a transfer or a Batch is said not to have answered. It was called cancelled.
- **The Plot shows that a connection was lost.** The band "Disconnected 14:32:07" was missing, and it also says "then another device", or "then perhaps another device" for one
  without an ID: one curve over two devices is no curve of either.

## 1.7.1 (December 2026)

On SDK 1.4.0 (`2854d01`) and UX 1.11.1 (`a8149b8`).

**The client builds in Debug on Windows again.** Opened in Qt Creator with its Debug kit, 1.6.1 and 1.7.0 ended with "too many sections" and "file too big" at
`DynamicConfiguratorProvider.cpp` of the UX. And the compiler no longer takes more than 15 GB of memory for the model of the large emulated device in Debug; its five minutes
stay. The program itself is the one of 1.7.0; whoever only uses it needs nothing.

## 1.7.0 (December 2026)

On SDK 1.4.0 (`2854d01`) and UX 1.11.0 (`66b261a`); what changed for a host is in the UX's MIGRATION.md.

- **What you were asked about is what is replaced.** A download or a file you open can wait for minutes; whatever comes to its place meanwhile, or is changed
  there, stays, and Transfers and Problems say so. The project's copy of a file is known again by its bytes, also after a tool that keeps the time of what it
  changes; a file in a folder you download into by its size and its time.
- **The tab in front, the file under it, what the keys act on and the file marked in *Files* are always one.** The arrows on the tabs change the file; Ctrl+Tab goes on by one from a
  tree and a table too, and it works, as Ctrl+W, in a Viewer that is a window of its own. The keys stay with you when you change the tab from another panel.
- **Opening the device's file asks nothing any more when you have changed your copy.** It opens beside it, *device, 14:20* and *your copy* on the tabs, and a line over it says what is different - a table and JSON by
  their values - with *Open your copy* and *Replace your copy…*. Only that one asks, and it says when your copy was saved. The question that came before every opening is gone; what it offered first is what happens.
- **Which one is written is said**: *Write your copy to the device…*, and "Write your copy of settings.json to Pump?". The tab of the device's own file cannot be edited or written: it is there to compare with. *Open with
  another program* hands over your copy from either tab.
- **Of a device without an ID the files say so too**, as 1.6.1 does of what was typed. Its copies are under *Serial COM6*, and two boards that change places there share them. The question before a write says "This device does not
  say which one it is: your copy was read at 14:20 from what was on Serial COM6 then.", and so does the line where a file opens beside your copy; a write that is stopped says that the file was changed there, or that this is
  another device. Before *Replace your copy* it says so as well, and "Write settings.csv to the device on Serial COM6?" names a place. A board with an ID of its own has a folder of its own.
- **A copy that another program changed is shown as it is** when you come back to the window. With edits that are not saved, or that you took back, it says that what you see is from before.
- *Save in the project* is *Save on this computer*: the device's file is not changed by it, and that is what it is about.
- **What you wrote to the device is not lost when the device forgets it.** One without a save has its old file again after a restart, and *Open* put that in the place of the only
  copy left, without a question. Your copy goes to `your versions` under its time now, its tab says *yours*, and the Log says where. So it was in every release before.
- **Save goes over what another program wrote only when you say so.** With edits in the tab it took the place of the other one's without a word, whatever the line over the file said. Now it asks: *Replace*, *Save a copy as…* or
  *Cancel*. So it was in every release before.
- **Discard is about the files that the question names.** Before another project, *Save as*, the project's end and the window's, what you had typed meanwhile into another file, in a Viewer that is a window of its own, was gone
  too. You are asked about that one after it.
- **Open your copy** leads to the tab with your edits, also of a file that you had opened from the project's tree.
- **What another program writes into a copy the moment it comes** is not taken for the device's own any more, and is not replaced later without a question.
- **A question leaves with its connection.** Another device at the same address is not asked about the first one's copy, and a place that you chose for a file of one
  connection is not used on the next: it is said, and you choose again.
- **The second question is on the screen when the first is answered**, also of two downloads.
- **Edits that you gave up for the device's file are in their tab until it is there.** They were gone, though the file could not be read.
- **Nothing comes into a project that was closed.** A file that was being opened, or was tried again from Problems, was written into its folder afterwards.
- **The device's version beside your copy is one tab**, read again there; a version that was another one is kept under the time it was read, the Log says where, and one
  that was the same is not kept twice. Each *Open the device's version* made a folder that nobody cleared.
- **A program of yours whose device has a struct's members in another order says so in the warning colour**, with each member and its place before and now: "Ki 2nd, Kd 3rd", "Ki 3rd, Kd 2nd". C++ with the numbers in
  braces still compiles then, and puts them into other members.
- **A file you open goes before the downloads that wait**, not behind them.
- **The reason of a failed transfer is never cut**, and the row says how often it was tried. *Retry* is *Try again*, and what is said of a copy says "on this computer".
- A device that got another name has one folder again when an earlier file is tried again; a changed copy could be out of sight.
- A file asked for by its row before a reconnect is found by its path, where it was refused when the device's list had become another.

## 1.6.1 (December 2026)

On SDK 1.4.0 (`2854d01`) and UX 1.10.0 (`42ad5c4`); what changed for a host is in the UX's MIGRATION.md.

**Update if you have two devices of one kind.** With the same firmware in both, and one connected after the other while the program ran, the second was taken
for the first:

- A value typed for the first and not applied stood in *Details* of the second as an edit of its own, and one press on *Apply* wrote it there. So it was with a write
  that had got no answer, with the arguments of a Command or a Service, and with a text that waited in a row of the Watchlist.
- Polling that a lost connection had stopped began on the second by itself.

The device's ID decides now, and no longer its description. The same ID: all of it comes back. Another one: nothing does, and the Log says once what was typed, and
for whom. A device without an ID may be the same one or not: *Details* shows its own values, and beside them "Typed before the break: 2000" with *Put it in*; polling
waits for *Start*, and *Execute* and *Call* until you have put it in or typed a value. The line comes again after another break, and what you do not take is in the Log.
**Give each of your devices an ID of its own**, the microcontroller's own number: one ID in every board is worse than none, for they are one device to the program then.

- **Polling comes back when a Field stood in *Details*** as the connection was lost. The Watchlist said that it would, and it did not.
- **After closing, the process stayed**, now and then: a drive or a script had answered in the moment the program went.

## 1.6.0 (December 2026)

On SDK 1.4.0 (`2854d01`) and UX 1.9.0 (`9971ae1`); what changed for a host is in the UX's MIGRATION.md.

- **You are asked before a file of the device takes the place of one here.** Several files downloaded into a folder that has some of them
  took their place without a word. Now one question names those that are there: *Replace*, *Skip those* or *Cancel*.
- **Download no longer offers the folder of the project's own copies**, where it took the place of a copy you had changed, while its tab
  went on showing the old bytes. It offers the project's *files* folder, and says so when the other one is chosen: *Open* reads a file there, and
  asks first.
- **Several files opened at once are all opened, or asked about, one after the other.** With two changed copies among them only the last was
  asked about, and the others stayed unopened without a word; without a project only the last one opened.
- **Read again over edits that are not saved is one question**, from the menus, the key and the Viewer's own buttons: the device's version
  beside your edits, your copy replaced and the edits with it, or neither. *Save* led at once to a second question, whether to replace what was
  just saved.
- **An answer counts for what was asked.** With a panel in a window of its own a file can be edited, or saved, or come to its place, while the
  question about it is up in the main window: *Replace* then asks again, about that file alone, and does not take what you did meanwhile.
  What comes to its place later, while the download waits its turn in Transfers or is read, is kept: Transfers and Problems say so, and *Retry* replaces it.
- **A file downloaded over one that is open in the Viewer** is shown there as it is now. When its tab has edits that are not saved, you are asked
  which of the two you want; a *Save* put the file from before in the place of the download without a word. Edits that you keep can be undone and
  done again; with none left, the tab's menu has *Show the downloaded file*.
- **Menus open again after a file went under one.** A file closed while the menu of its tab was open left the window without that menu and
  the one of the project's files.
- **A closed Plot says what it still reads.** Plots 2 to 5 go on reading their curves when they are closed, so that there is no gap when they
  are opened again; on a slow line that takes time from the values in sight, and nothing told of it. *View > Advanced* says *Plot 2 (closed,
  still reads 3 values)*. Open it and take the curves off with ×, or let *New Plot* empty it.
- **Your programs, with two windows of the client:** a program that the other window had found elsewhere stood as *gone*, with its new
  folder, until this window came to the front. It is looked at in its new place at once.
- **A recording begun right after connecting is the device's.** Within the moment in which the device still says its name, *Start* made a
  recording of a device without one, in a file of its own that nobody finds. It waits for the name now.
- **The Trend goes on to the new run in a project opened again.** It stayed on yesterday's, though that was the newest; only the run written
  since the program started gave way to the next. An earlier run that you chose stays, as before.
- **The Trend's lists stay where you are while a run is recorded.** The file is read again every three seconds then, and each time the list of
  runs began anew: the marked row went to the newest run and a scrolled list to its top, so that Enter or a click took another run than the one
  meant. The mark and the place stay now, also as a session comes above them, and a click is taken though the reading falls into the middle of it.
- ***+ Value*, *From another run…*:** the same, and once a new session had come, the values shown there were those of another run. The keys
  stay on the value that Space has plotted.
- **A long recording in the Trend is a line, not a row of dots**, with an hour or a day of it in view; the axis goes on to days and weeks, and the cursor and
  Measure say the day.
- **What is saved, copied and measured of a long recording says what it is**: with more than 16,384 readings of a value in view it is the lowest and highest of
  each piece of time, and nothing told of it. Zoomed in it is every reading.
- **The Trend's *Save values as CSV…* writes a table marked as UTF-8**, so that a spreadsheet reads "°C" rightly.

## 1.5.0 (December 2026)

On SDK 1.4.0 (`2854d01`) and UX 1.8.0; what changed for a host is in the UX's MIGRATION.md.

- **A Qt program of your own for your device, from the client.** *Device > Your own Qt program…* makes it: with a device connected and Fields in
  the Watchlist, Enter is enough. A table says beforehand what each Field becomes, a number, a slider over the device's own range, a list,
  a check box, and which ones get a curve. What comes out is a small project of Qt Creator, all yours; nothing of it knows this client.
- **What it needs is one list**: Python, Qt and the Telemetry libraries, each with where it is or what to do.
- **After a new firmware the tab *Your programs* shows what changed for each of them**: what is gone, another unit, another range, and where the
  build will say it. *Update* replaces one file, `device\descriptor.bin`, and can be undone. A program works with any firmware or with only one, and
  that can be changed later, both ways.
- **Programs made by hand or taken from git** can be added to the list, and *Create it* writes the one file that git leaves out.
- **Everything can be done without the window**: *The same by hand* has the commands, with your paths and your choices in them, and *Give it to
  others…* and *Into a Qt program you have already…* are steps to follow. The window never runs git or a build, never sets a variable of the computer, and never
  disconnects by itself.
- **Read-only holds for files too.** While changes are locked no file goes to the device, whichever way it was asked for: not one that waits its
  turn, whose row in Transfers then says why, not one begun again from Transfers or from Problems, and not from a question that is still on the screen.
  What is being written at that moment goes on to its end, for a file part old, part new helps nobody.
- **A CSV table in the Viewer could stop the whole window for good** when its tab had certain sizes, most easily in a narrow one with few columns.
- *New project…* says what it is for, and leads on whoever meant a program.
- A button in the accent's colour shows when it has the keys, and a check box that cannot be ticked looks so.

## 1.4.0 (December 2026)

On SDK 1.4.0 (`2854d01`) and UX 1.7.0; what changed for a host is in the UX's MIGRATION.md.

The panels *Log* and *Problems* are the library's now, the first of this program's windows that a program of one's own can
take too. They do all they did, with the mouse, the menus and the keys, and this besides:

- **A Batch leaves a line in the Log.** Its writes, Commands and Services left none. It is one line for the whole run,
  *Batch  5 of 6 done · 1 refused*; opened, it lists every item with what became of it. A Batch that only reads writes none,
  as before.
- **Clear can be undone**, from the line that says *15 events cleared* and from the Log's menu. One press on a small
  picture took everything. Ctrl+Z stays the window's own Undo.
- **What you read stays in its place.** An event that is open below the newest one no longer moves away as others come; a button
  counts them, and Home follows the newest again. End is there at once, however long the log; it crawled before. Page Up and Page Down work.
- **The filter looks everywhere:** through all of a list, not its first 20 lines, for the words in any order, `refused 28`, and
  for the time, `14:02`. A filter that hides the open event keeps it, and brings it back in the middle of the list.
- **A saved or copied line says its day**, a saved log also which device it is of, how many events are in it and what
  they were chosen by; the dialog offers a name. In the list the day stands over the events of another day.
- **Copy is never grey while there are events**: with none open it copies all that are shown, and Ctrl+C too. The menu opens
  without an open event as well.
- **An arrow marks a line that has a list under it.** Nothing said that it opens. An empty Log says what will come, or
  *Show all events* where a filter hides them, and at the end of a full one it says that older events are gone.
- **Ctrl+F goes to the Log's filter from every control of the Log**, and from the rest of the window while the Log is in front
  and what has the keys finds nothing in itself. Down goes from the filter into the list.
- **In Problems *Go to* and the fix stand on the row**, always, and the time beside them. The fix was seen only under the
  pointer. *Go to* of a problem that has no place of its own opens its line in the Log; it showed the Log and left you to
  look for it.
- **A failed transfer that is tried again and then cancelled** leaves Problems. It stayed there as an error. Not one that was
  writing: Problems says that the device's file may be part old, part new, until it is written whole.
- ***Retry* after another connection** says in Problems that the transfer is not tried again and what to do. Nothing one
  could see happened.
- **Execute Batch asks first** where an item may have run already: a Command that the device answered with an error of its own, after it
  may have begun. It asked only where the answer was lost, and a second press ran the Command again.
- **"Refused" is what the device did not do.** A Command that ran and failed is *failed on the device*, and one that may
  have run, for the device answered with an internal error, is *not confirmed*, a warning. The Log called both refused, and who reads
  that asks again. What waited too long for the connection says so, not that the device did not answer.
- **Disconnect no longer says "Resolved" of a value past its range.** Nothing was put right; the problem goes with the device.
- **The Plots' tabs stand in their order**: Plot, Plot 2, 3, 4, 5, however they were opened. Each stood in front of the one opened
  before it. An arrangement that was saved so comes back in order.

## 1.3.0 (December 2026)

On SDK 1.1.0 (`9cfab44`) and UX 1.4.0; what changed for a host is in the UX's MIGRATION.md.

- **The device's defaults, with one press.** Under the table of values in Details and in the Batch's pane there is a button:
  *Reset Gain to default (1 V/V)*, or *Reset 3 values to their defaults* and beside it what they become. It fills the
  draft, nothing is written before Apply, and *Undo* stands beside it. Until now only a right click led there.
- **An array of the device as a picture.** A tab *Arrays* beside the Plot shows one at a time: the samples of a wave as a line, a
  spectrum as bars. *Show as a picture* in the row menus of the Device tree, Details and the Watchlist opens it, and
  so does *View > Arrays*. What one step of the array is, the device does not say: type it under the graph, `0.1 ms` or
  `50 Hz`, and the axis, the cursor and *Copy* speak in it. The project keeps it for each array, with line or bars and
  the array shown. The device is asked only while the tab is in sight. Over a serial line an array takes at most half of
  it, and the Watchlist goes on beside it.
- **Plots 2 to 5 take values from the Device tree**, by a drag, from the tree's menu and with a *+ Value* of their own;
  what the Watchlist does not read is read for them. The tree's menu plots where the Watchlist's does: on the Plot
  last in focus. Past 8 curves *+ Value* offers to open another Plot for what is typed. A Plot that is closed goes on
  reading its curves, as the first one always did, so that they have no gap when it is opened again; × takes them off.
- **Importing a file and *Save project as*** left a line about a fault of this program in Windows' event log each
  time. Nothing was lost by it; it is gone.

## 1.2.2 (December 2026)

On SDK 1.1.0 (`9cfab44`) and UX 1.3.1. Corrections only; most of them were found with 1.2.1 on a real board.

- **A value dragged onto the Plot is drawn.** From the Device tree every drop was refused with *Add these to the
  Watchlist first*, also for a value the Watchlist read; from the Watchlist no drag began at all. Now both work, for
  several rows at once too, and a value from the tree is drawn without joining the Watchlist. Plots 2 to 5 take what is
  dragged from the Watchlist; from the tree they still ask for it to be in the Watchlist first.
- **+ Value is on the Plot again.** It was missing since 1.1.0, for the same reason as the drop from the tree.
- **Plots 2 to 5 keep their curves.** A read in Details, or the device that connected or went, took them away.
- **Units stay in the Watchlist's tree.** They vanished on the change from List to Tree.
- **A state on the Trend keeps its name** with *All runs*; it was *Code 1* there.
- Several values of other runs, laid over the one shown, all come with one look, those with a late first reading too.

Tried on a NUCLEO-H7S3L8 over a serial port: reading, writing, refusals, files, a Batch, four minutes of Plot and
recording, the line lost in the middle of the recording. The line was lost by the program; the cable itself has still not been pulled.

## 1.2.1 (December 2026)

On SDK 1.1.0 (`9cfab44`) and UX 1.3.0; what changed for a host is in the UX's MIGRATION.md.

Recording and large lists:

- **A short pause of the disk no longer stops a recording.** 1.2.0 ended it when 128 requests waited, a tenth of
  a second at the highest rate, or when another program held the file for a second. Now up to 32 MiB
  wait: 24 s of 2,048 values read as fast as the device answers, a quarter of an hour of 1,024 values read once a
  second. What waited is written several times faster than before, so the recording catches up while the polling goes
  on. A disk that is slower than the reads still ends the recording, with the same words and the time of the last read
  that is saved.
- **A file that another program holds is waited for 30 s.** The status line says so and until when, and closing the
  window meanwhile asks whether to wait or to *Close now*.
- **A recording takes the whole Watchlist**, 8,192 values, with long paths too. It took 3,640, and 1,820 with paths
  of 200 characters.
- **Editing the Watchlist quickly while it is polled no longer ends the recording.** More than 8 changes between two
  reads did: *A completed Watch request could not be assigned to this recording.*
- **The faults the notes of 1.2.0 name are gone**, that of the Trend with them (below). When the Watchlist could not be read, at the start or later, and
  the Plot drew a value that is not in it, *Recording* stood for good and nothing was saved: the recording ends now,
  with the reason, and the Plot's reading with it. And *Read all now* that stops half way no longer reads *History
  saved*: *Recording stopped: The Watchlist was not read to its end*, why, and up to when it is saved.
- **The Trend offers every run.** It took the runs out of the newest 4,096 recorded values, so a long list, or a
  project with many recordings, hid its older runs, and the same run before its Watchlist changed. Every run and session
  is listed now, up to 4,096; the values of an older one are read when it is chosen, and *All runs* draws a value
  through all of them. A project with many recordings opens faster too.
- **The Trend says that there are no readings only when there are none.** 1.2.0 said so for a moment when a run or *All runs* was
  chosen, and until another run was chosen when a recording ended at the wrong moment; the last reading
  could be missing from the curve then. The readings were in the file. In a recording of more than 8,192 values a value
  read for the first time just as the Watchlist changed was shown without readings until the project was opened again.
- **The Trend says why a recording can't be read** - its file gone, damaged or held by another program - where the graph would
  be. It said *Reading the recording…* for good, and *No recorded value matches* in + Value. Once the file can be read,
  opening the run picker brings what was missing; another run had to be chosen before.
- **A project may hold a full Watchlist.** Its file is written without line breaks and indents and may be 8 MiB; at
  1 MiB, some 6,000 to 7,700 rows, every save failed. A project of 1.2.0 opens as it did. **A project whose file is
  larger than 1 MiB can't be opened in Client 1.2.0. It answers "a regular project file of at most 1 MiB is required"**;
  nothing in the file is lost, and 1.2.1 opens it.
- **What was saved opens.** A project with more than 4,096 rows in a number format of their own was saved and then
  refused as a whole. Now it opens. A saved view that is damaged or too long costs only the view: the values, the
  open documents and the Plots are there. Problems says so, and that the next save writes the new view over the old one,
  the value limits with it.
- **Start, Read and Start polling say what is missing**: no project, no connection, an empty Watchlist, polling
  already on, Details reading, a Batch running, a value that can't be recorded, by its name. It was one
  sentence for all of them, *Open a project, connect and choose watched Fields before recording.*

Serial, the keyboard and the words:

- **Serial.** A device that stops answering while it is being connected, or whose replies come damaged from
  then on, is said to have stopped answering; the window called it *Not a Telemetry device* and sent the user
  to the port and the baud rate. One that answers, but not with an answer, is said to have given one that
  cannot be read. A driver that does not answer while the ports are listed leaves the list
  empty for some seconds and not for good, and no longer keeps the program from ending.
- **The keyboard reaches what the mouse does.** On the start card and in the connection panel Tab goes to every
  recent project, every recent connection and the methods, in the order they are read, each with its frame and
  brought into sight; Enter opens or connects. The Watchlist's own controls are out of its reach while the
  start card hides them. *From another run…* of the Trend is chosen with the arrows and Enter.
- **The start card marks the device that failed**, wherever its row has moved to, and no other.
- In the connection panel a double click on a recent connection connects. A second click on the Trend's run or on
  *+ Value* closes the list it opened.
- **Words that are true.** The Log's filter keeps its name when the panel gets narrower or wider. An & in a
  project's name stays in the menus. A command that is off says what it waits for, in the palette and in Files.
  *Go to* leads somewhere from every problem. Plots 2 to 5 say that a device has no telemetry, as the first
  does. A download whose connection ended while its place was chosen says so in the status bar and the Log.
- A value's Properties stay whole inside the window. The emulated device takes a shorter sample period at once.

Projects:

- **Two windows keep one list of recent projects.** Each wrote the list it had read at its own start, so of the
  projects opened in two windows one window's were lost, and what one removed came back. A window reads the list again
  before it writes now. A project on a drive that is gone is asked for once and not at every showing of the list, and
  the program ends without waiting for the drive.
- **Two project files in one folder.** Neither could be opened: *Open one of them* answered for both. The one you name is
  opened now, by *Open project…* or a recent row. The folder alone is still refused, and says how to go on. Such a folder
  is one window's at a time.
- **New project does not wait for the disk.** The disk was asked at every letter of the name, in the window's thread. It is
  asked once now, when the typing rests, and beside it: a slow share no longer holds the keys up. Enter with the last
  letter still creates the project.
- **Closing waits for every answer the device still owes**: to a value written from Details or the Watchlist, a Command,
  a Service, or a Batch with any of them. They were cut without a word. When the answer takes longer than
  a moment the window asks, says that the device may have done it already, and offers *Wait for it to end*, *Close now*
  and *Cancel*. Refused or lost, the window stays open and says so.
- **Closing over several things at once** - a file being written, an answer awaited, a recording being saved - asks about
  each once, and *Close now* at each closes the window. *Close without saving*, asked when the project's file is gone, did not
  close it while polling or a recording was on.
- **A project opens as it was saved**: a file in Table, Text or Hex, which came back in its first view; the folded branches
  of the Watchlist's tree, which all opened; the arrangement of a project from before 1.0, which was kept only when the
  project was given at start. A Watchlist that the device was too busy to take as the project opened is put on it when it
  is free; until the next connection what was changed in it was not saved.
- **Save project as** gives each file the time it was written, so without a device the Modbus map of the same device is
  exported from the copy; it could be another's. And every file is on the disk itself before the copy is a project.
  Another project's file in the folder is not taken along.
- **The Modbus map kept in the project** is not deleted any more when another program holds it as the device connects, and
  the Log says why when a map could not be kept.
- *Open with another program* goes with its tab: closed while the file was read, a later *Open* started the program after
  all. And without a project the question at closing names the window's layout, not "the project".

A recording made by 1.2.0 opens in 1.2.1, and nothing is converted. Client 1.2.0 opens a recording made by 1.2.1 as well, and
records on into the same file. Its Trend lists 4,096 values, those of the newest run first and by name, and says
*Only the newest 4,096 recorded series are listed*: of a run with more it offers neither the others nor the
older runs. They stay in the file, and 1.2.1 offers them all.

Known, for the next version: with *All runs* on the Trend a state is called by its number, *Code 1*, and not by its
name; with one run it has its name. It was so in 1.2.0 too.

## 1.2.0 (December 2026)

On SDK 1.1.0 (`9cfab44`) and UX 1.2.0; what changed for a host is in the UX's MIGRATION.md.

- **A device on a serial port.** *Serial* stands beside TCP in the device list: the ports present with
  their descriptions, or one typed, and the baud rate, 115,200 by default. A port that is taken, absent,
  silent or pulled out is said in words, and Reconnect works once the cable is back. While a slow line is
  read, the header says how much of the device's description is in. Building the client now needs Qt
  Serial Port; `-DTELEMETRY_CLIENT_SERIAL=OFF` builds without it.
- **Units and ranges in sight.** In Details and in the Batch the unit stands beside every value,
  read or not, and a Range column says what the device declares (`0 to 300`, `≥ 5`). A Batch row
  reads `value=2.5 V  factor=1.2 V/V`. *Copy value* in a row's menu gives the bare number.
- **Details holds still.** A Field shows the same table before and after its first read, a dash where
  a value will stand. A picked Field is read once by itself; nothing is written or executed by
  itself. A value once read stays, muted and with its time, when a later read fails or something may
  have changed it.
- **Details uses the room it has, and its buttons stay where they are.** The table runs over the whole pane;
  what the endpoint is, its size, ID and Modbus registers, stands beside it from about 700 pixels. Read,
  Execute and Call keep their place in every state, and the status has a line of its own under the title.
- **A lost link loses nothing on the screen.** Details and the Batch keep the values with the time they were
  read. An edit not applied waits. A write that was sent and never answered says so, *Unknown: sent 21:07:12,
  no answer. Read to see what the device holds*, and is not sent again by itself.
- **Refused is not failed.** Done, refused, failed and unknown are four outcomes with one set of
  words, in Details and in the Batch.
- **A Batch that stopped says where.** What was refused, what was not sent; *Execute items* sends only
  what was never sent, and *Execute again from item* asks first when something there may have run.
- **Columns are sized by their lines.** A line stands between every two titles; drag it, Esc puts the
  widths back, a double click fits.
- **The Viewer.** Text is selected as in an editor. The Modbus map keeps its address columns in sight,
  its rows are selected and copied, and it has Find, a filter by table and access and *Go to address*.
  The Descriptor shows all that is declared, in columns. A row of either leads to Details, the Device
  tree, the Watchlist or the Plot.
- **The Plot glides** while it follows, instead of stepping with every reading. *Move smoothly* in its
  menu turns that off and gives the processor time back.

What could record the wrong thing, lose work or say what is not so, corrected:

- **A number refused in an array left a part of itself.** With 300 typed into a cell of a `u8` array, a click on
  another cell kept 30, and Apply would have written it. The value from before the edit stands again, and a line
  under the cells says why, and stays: *[3] not changed: “300” · u8 takes 0 to 255.*
- **A project that did not open starts nothing later.** Polling asked for a project, and the one chosen was
  gone, was refused or was cancelled: the next project opened, however much later, lost its saved Watchlist
  and began to poll and record by itself. It opens as it was saved now.
- **A recording that stopped by itself says so.** *Recording stopped: The storage could not keep up with the
  reads. Saved up to 24 Dec 15:22:51.* A lost connection, a storage that fell behind and polling that failed
  read *History saved* before, like a Stop. Now Problems, Trend and the status give the reason and the day
  and time of the last read that is in the file, or *No values were saved.* Stop, Disconnect and closing the
  project or the window end a recording as before.
- **A new project starts clean.** One made after another project was closed, or while one was open, took over
  its limits, number formats, columns, sort, folds, tree and interval, and saved them as its own; made from
  an open one it took the Watchlist and the curves too. Fields chosen with no project open still go into the
  project made for them.
- **An import cut off leaves nothing behind.** When the program was killed or the power went while a file was
  imported, the part already copied stayed in the project's `.telemetry` folder for good, and *Save project
  as* copied it. The project removes it when it is next opened.
- **More values than a recording takes are refused in numbers.** *8,192 values are watched, and a recording
  takes the first 3,640 of them. Remove 4,552 values from the Watchlist to read or poll it.* Read and Start
  polling record what they read, so such a list was refused before too, as *Invalid or excessive recording
  context/limits*; one that grew too long while it was polled lost a read. The Watchlist itself holds 8192
  values; the number a recording takes is lower when their paths are long. A list of which the connected device
  has no value says that: *None of the watched values is on this device.*
- **Writes to the device that end together ask one at a time**, each about its own file: the answer to one could
  go to the file of another. When the connection or the project a question belongs to is gone, it says so and
  writes nothing.
- **"Wait for it to end" closes the window only when the file was written and read back the same.** It closed
  after a write that failed, stopped part way or was not checked too, before anybody could read that.
- **Serial connects to the port its field shows.** The likely port stood in the field while the window said
  *Choose a port*, and a field that was cleared was filled again. A device that falls silent is named before
  the request's own limit.
- **The emulated device takes 23.5 and 23,5 as the same number** whatever the system's locale. With a decimal
  comma in Windows 23.5 was taken as 235. Any other text is refused in words, and the value stays.
- **Enter on the × of a recent project** removes it from the list; it opened the project.
- **A double click on a recent project** opens it and does nothing else. The second click could land on a device's
  row, which had come under the pointer, and connect to it.
- *Your own panel*, an empty place for a program of one's own, is gone: this client stays the tool that checks a
  device. A layout saved with it opens with everything else in its place.
- **The emulated device without a window** is built beside the program: `telemetry-demo-device --port 5577`. In
  Qt Creator the project's tree follows the folders on the disk, and Run offers the client alone. The CMake
  targets `telemetry_qt_client_app` and `telemetry_demo_device` are now `telemetry_qt_client_lib` and
  `telemetry_demo_device_lib`.
- Repaired: a table of Details could begin with a gap; an item chosen before the Batch was opened
  showed its values twice; a draft that was not written could pass for the device's value; a click on a
  dialog's button was lost when the mouse moved a little over a tree, the Watchlist or the Batch.
- With UX 1.1.1: a float reads as it was meant, `0.2` and not `0.200000003`, alike in every window. A
  value that is the whole Field has its name in the Batch's item pane and in Details before a read. The
  Batch's "+" row takes the lines Ctrl+C copies, enums included. In the Modbus map a tooltip says what the
  part after `#` is, and the row menu has no empty strip. A file longer than the device's receive buffer is
  written in pieces the device takes; the device says its size when it is built with SDK 1.0.2.

Known, for 1.2.1: when the Plot draws a value that is not in the Watchlist, and only the reading of the Watchlist
ends by itself, the status goes on saying *Recording* though nothing more is saved. And *Read all now* that stops
half way reads *History saved*, for the part that is. The Trend may say *No readings of these values in any run* for a
moment after a run is chosen; and, when a recording ends just while the Trend lists its values, until another run is
chosen, though the readings are in the file.

## 1.1.0 (22 December 2026)

Built on SDK 1.0.0 (`d0722a1`, API frozen, descriptor metadata [3,1]) and
UX 1.0.0 (`ed11b2b`). Checked before the tag: this program's GUI gate (62 of 62), the
device server's stack on a real Cortex-M7 (NUCLEO-H7S3L8: a Batch of 32 takes
2860 bytes at `-Os` and 4352 at `-O0`, as in QEMU), and serial on the same board,
from the SDK's client and from a QML session.

- **On the frozen APIs.** The SDK's and the UX's public APIs are frozen at 1.0.0
  (UX MIGRATION.md, "1.0.0: the API frozen"). 28 of the UX's 71 QML files are
  now `internal` in its qmldir; every type this client uses stayed public, and
  no change in the client was needed for it. The `api/listing.txt` files of the
  SDK and the UX guard part of the interface, not the compatibility of
  behaviour, so the regression tests stay important.
- **The emulated device's Rich and Large profiles publish no Modbus map.** They
  listed an empty `modbus.bin`; now they list no such file, which is what the SDK
  contract says of a device that does not declare a map. The client says "This
  device publishes no Modbus map" either way. Basic keeps its map.
- **The emulated device runs on its own thread.** It keeps producing and pushing
  values while the window is busy. (Rows the Watchlist polls instead of having them
  pushed still wait for the window, and a very long stall makes the device skip
  pushes by design.)
- **Recordings take a sixth of the space.** About 36 bytes a value instead of
  about 215: nine minutes of a busy device that took 424 MB take about 70 MB.
  **Recordings made before this version are not read and not converted.** The
  Trend says so, and Record refuses to write into such a file and leaves it as it
  is: start a new project, or remove the old recordings with File > Clear
  recordings.
- **The window follows the mouse again.** Dragging a divider or the window's edge
  with a long recording loaded redrew the Trend behind its tab at every step, about
  a third of a second each time. A Plot nobody sees draws nothing now.
- **Limits on the Plot.** A curve's limits are drawn as dashed lines: the range
  its device declares in long dashes ("max 10 A"), the limits you set in the
  Watchlist in short ones ("high limit 5 A"). They show for the only number on
  the Plot, for the focused curve, and in each lane when the numbers are
  stacked. The values still fit the readings alone; right-click the graph for
  "Fit values to limits" (Shift+A), and for "Show limit lines" to turn them off.
- **Units and limits on the Trend.** A recording now keeps the unit and the range
  the device declares for each number, and the Trend shows them as the Plot does:
  units on the chips, in Measure, on the axis and in the copies, the device's
  range as lines ("Show limit lines", "Fit values to limits"), a value past its
  range marked.
- **Units on a Service's response.** The answer's values show the unit and the
  range its device declares, in Details and in the Batch's pane, before a call
  too; a value past the range is marked as any reading is. Alt+Enter on it shows
  its type, unit and range (it showed the Service's own path before). The Modbus
  map's rows of an answer, and its exports, have the unit and the range too.
- **Writing what the device holds already.** A value written from the Watchlist
  that the device held by then - another program had written it - was reported as
  "not written: refused 14". Nothing is sent, and the row says the value is there
  already.
- **The same keys in every tree of values.** Details, the Watchlist's Tree and
  the Viewer's values, descriptor and JSON trees take the Device tree's keys:
  Home and End, Right to open and step in, Left to fold and step out, `*` and
  `-` to open and fold everything under the row, Enter to fold a branch. In
  Details, Ctrl+C copies the row's path.
- **One menu on every row.** The right-click menu has one order in the Device
  tree, Details, the Watchlist, the Batch, Files and the Viewer: what the row
  does, Copy, export or remove, expand and collapse, Properties last. It shows
  only what the row can have, and opens at the row from the Menu key or
  Shift+F10. Properties is now in the Device tree's and the Watchlist's menus,
  expanding and collapsing in the Watchlist's Tree and the Viewer. The
  Watchlist's menu no longer offers the default of a value shown on that row
  before List and Tree were switched.
- **The Viewer's trees look like the others.** The same icons, indents and
  guides as in the Device tree and the Watchlist. The Modbus map's function
  codes are headed "FC".
- **Panel tabs that do not fit.** When a group has more tabs than it is wide, the
  tabs scroll inside their bar; they no longer show over the panel beside it,
  and each close cross stands on the tab it closes. Before, the cross of the
  current tab could stand on its neighbour.
- **Values the device sends on its own.** A push no subscription of this
  connection asked for - another program's, or values a device sends unasked -
  is no longer dropped. While the Watchlist polls, its values show on the
  watched rows they belong to, marked with an arrow into a corner and "Sent by
  the device without a subscription", and on the Plot's curves; Problems counts
  such pushes until the connection closes.
- **The Plot reads its own curves.** A value dropped on the Plot or ticked in
  its + Value is drawn without becoming a Watchlist row: the Plot reads it
  itself, with the Watchlist's Start, Stop and interval, and leaves it to the
  Watchlist once the Watchlist holds it. A curve's menu has Add to the
  Watchlist.
- **Columns you arrange.** Every panel with a header row - the Watchlist (List
  and Tree), the Device tree, Details, the Batch, Files, the Viewer's table,
  Modbus map and Values views, and Plot › Measure - lets you drag a column
  heading to move it, drag a divider to resize it, and double-click a divider
  to fit it. The right-click menu on a heading shows or hides the optional
  columns. Until you change a column it keeps the automatic layout. Your
  layout is kept per panel in your workspace, sized in step with the zoom, and
  Reset Columns puts it back, undoably.
- **Requests start at the device's defaults.** A Command's or Service's
  arguments start at the defaults the device declares, and at zero where it
  declares none, in Details and in the Batch. A request still at those values
  is not an unsaved change: choosing another endpoint asks nothing.
- **A device's step.** A value whose device declares a step shows it in its
  range line ("Range 0 to 10 V/V · step 0.5 · default 1"). Up, Down and the
  wheel in an open editor move the value by that step, held to the range;
  nothing is sent until the value is kept.
- **Watchlist marks keep their place.** The pushed and read-back marks sit in a
  fixed slot at the left edge of the Value column, so the digits no longer move
  when a mark appears or goes.
- **Limits in every view.** The Device tree and the Viewer give a value's unit a
  slot of its own, right of the digits. A value outside its device's range is
  refused before it is sent from every place that sends one - the Batch's "+"
  row, Execute (the whole Batch, naming the item), a Watchlist write. Page Up
  and Page Down in an editor move ten steps. Details' menu sets a branch back
  to its defaults, and Alt+Enter shows a value's properties: its path, type,
  unit, range, step and default.
- **The device's Modbus map.** A device built with a Modbus map publishes it as
  `modbus.bin`. Details then says where a Modbus master reads the value on show
  ("Holding 0x0000 · 40001 · FC 03/16 · f32 · range 0 to 10 V/V"), right-click
  copies it, and a value's properties say it for each member. Device › Export
  Modbus Map saves the whole device's map, and a right click in the Device tree
  saves what is under a group or a Field, as an Excel workbook (a sheet per
  table) or as CSV, for whoever configures the SCADA. The Viewer opens
  `modbus.bin` as a table. With a project open, each connection keeps the
  device's descriptor and map in the project, so the map exports without the
  device too ("Export Modbus Map of bench-a (kept in the project)…"). The
  client never speaks Modbus itself. The emulated device publishes the Basic
  tree's map.

## 1.0.0 — 12 December 2026

The first release of Telemetry Client: a desktop program for any device that
speaks the Telemetry protocol. It needs nothing generated for the device:
everything it shows comes from the descriptor the device serves at connection.

### What it does

- **Connect.** You can use a TCP device, a serial device (on the same
  `session.bin` profile as TCP), or the built-in emulated device, which needs no
  hardware. The start card offers the last projects and connections.
- **Find.** The Device tree shows the device's groups, Fields, Commands and
  Services, with a kind glyph and kind word on every row, find by name, path or
  type, and live values on request. Details shows any endpoint, with its ID,
  path and a copy of its request.
- **Watch.** The Watchlist holds up to 8192 values. Reading or polling them
  records them, and a recording takes fewer: 3640 with paths of up to 64
  characters, less with longer ones. They are polled in portions
  or pushed by the device. The Watchlist has List and Tree views,
  Original/Dec/Hex forms, user limits, saved parameter sets, and Min, Max,
  Mean, Age, Range and Default columns.
- **Plot and record.** The Plot draws watched values live and can measure
  them, and up to five Plots can be open at once. While a project is open,
  every watched value is recorded into it, and the Trend reads those
  recordings back without a device.
- **Change.** You can write a Field from Details or the Watchlist, run a
  Command or call a Service. A Batch runs many operations, using Mixed Batch
  where the device supports it. Undo and Redo cover the edits that are not yet
  sent. Changes are off until you allow them.
- **Files.** You can browse, download, upload and view the device's own files.
  The Viewer reads `descriptor.bin`, `values.bin`, JSON and text files, and
  shows any other file in hex.
- **Projects.** A project is one `.tproj` file. It keeps its connections,
  layout, Watchlist, Plots, recordings and the device files you took.
- **The window.** Panes dock, tab, float and come back. There are
  perspectives, a command palette, zoom from 80 to 200 %, and compact density.

### New since the last internal build

- **The device's units, ranges and defaults (VL-1).**
  - Details, the Batch and the Watchlist show a unit beside each value.
  - While you type a value, the range and default show under it.
  - A number outside the device's range is refused before anything is sent.
  - Reset to default is in Details and the Batch. Write the default is in the
    Watchlist.
  - A reading the device reports outside its own range is marked in the
    warning colour, with a glyph and words.
  - The Device tree, the Viewer and the Plot carry the units too.
- **Contrast and keyboard (S4-E).**
  - Every text the window draws meets WCAG 2.2 contrast in every state, and the
    checks measure this on screen.
  - The keyboard walk now also runs with every pane open.
  - Keyboard focus on a flat button shows the focus ring.
  - The Problems list and Details' tables now have names a screen reader says.
- **Kinds in words (NT-1).** Every row that shows a kind glyph also says its
  kind (group, Command, Service, Field, member, element), in Details, the
  Watchlist, the Batch, the Device tree and the Viewer.

### Build

- Qt 6.12 desktop with MinGW 15.1.0 64-bit (or a matching compiler), CMake and
  Ninja; see the [README](../README.md).
- The libraries are git submodules at fixed revisions: telemetry-sdk and
  telemetry-ux in `third-party/`. CMake builds them with the program.
- `tests/run_all.py` is the release gate. It drives the real window against
  the emulated device and against real TCP and serial peers.

### Left for later

Each of these items has a row in [ROADMAP.md](ROADMAP.md):

- **A screen reader on the real desktop (S4-E).** Checking with NVDA or Narrator
  is the owner's own check. The keyboard walk and the contrast are automated.
- **Data that stopped arriving while builds ran (NF-1).** This was seen once and
  is still being observed.
- **A Command's confirmation, time and decimals from the descriptor (S4-D).**
  This waits for a descriptor convention.
- **The UART device server on the NUCLEO board (SDK #90).** This needs the
  board connected.
- **Units in recordings, and requests starting at the declared defaults
  (VL-1).** The Plot's shared axis title also waits.
- **"Live, not committed" with Commit and Revert (S6-B, S6-C), and opening a
  `.tproj` by a double-click (PF-1e).** Both were moved out of 1.0 on
  12 December 2026.
- **The Modbus map (MB-1).** It is decided but not built. The client will only
  read the device's `modbus.bin` and export it, and will never speak Modbus
  itself.
- **Light and dark theme packs (TH-1).** These are deferred.
