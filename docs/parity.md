# Parity with the JavaScript Play

ParlorNet Play in OpenGL replaces the JavaScript Play that the parlornet repository served at `/play/` up to its version 0.3.18 (`adapters/play/` there). This page compares the two, part by part. Each line says what the JavaScript Play did and how this program does it. "The same" means it behaves and looks alike. "Changed" means it was changed on purpose, and the line says how. "Left out" means this program doesn't have it, and the line says why.

Five games have boards here, as in the JavaScript Play: Backgammon, Reversi, Grid Words, Cannon Fire and Rummy Tile Classic. The JavaScript Play showed the parlor's other games with a plain view of the game's lines and its moves as buttons. Here they are marked Not in Play. Their tables are listed, and their buttons look disabled and explain that the game is played on the classic pages, by telnet or with its own programs.

## Screen readers

ParlorNet Play in OpenGL is a canvas program and is not offered as accessible. The server's plain web pages are the accessible version, and they are the default basic interface. The web page has a link to them before the canvas and gives the canvas a name that says so. It also keeps a hidden copy of the screen's buttons and fields and a live region, and these are not a promise of access.

## What is not here

These are the lines marked "Left out", gathered in one place.

- Games without a board here: Checkers, Dots and Boxes, Five in a Row, Mancala and Naval Combat. They are listed as Not in Play.
- Flat drawing on a 2D canvas. The program draws only with OpenGL.
- Number boxes for Cannon Fire's angle and power. The sliders and the keys set the exact values.
- Grid Words' box for typing a whole play, and its legend of the premium squares.
- The lists of moves as buttons, the typed steps and the How to play notes of Reversi, Backgammon, Grid Words and Rummy Tile Classic.

## Connecting, signing in and the session

| The JavaScript Play | Here |
|---|---|
| Says which browser and system it runs in with `IDENTIFY PROGRAM` and `IDENTIFY MACHINE` on every connection, before signing in. | The same. The web platform works out the browser and the system in the same way. |
| Asks for the message of the day, then resumes the session with `SESSION`. | The same, and `SESSION` waits for the message's reply, since the Play extension answers it at once. |
| The message of the day opens when it has changed, with its addresses as links, and the speech-bubble button shows it again. | The same. This machine's storage keeps the hash of the text where the page kept a cookie. |
| The message of the day was text in a box that wrapped its lines. | Changed: it is drawn in a fixed-pitch face, 73 columns wide, in a framed area of a fixed size (20 lines tall, or less on a short screen) that is never wrapped, so an operator's ASCII layout and leading spaces stay where they were. The area scrolls with the mouse wheel, a finger that drags and flings it, the arrow keys, Page Up, Page Down, Home and End, and has a scroll bar. On a narrow screen the text is made smaller to fit 73 columns. The message may be as long as the server sends. It is the same at all three steps of Graphics detail. |
| Sign in and New account as tabs, the server's questions one at a time, and yes or no as buttons. | The same, drawn in GL. |
| A real form for the name and the password, so password managers work. | The same. The browser's own form lies over the drawn fields for signing in, for a new password and for a password the server sent. |
| Stay signed in, with a key in a cookie the page never reads. | The same on the web. A platform without cookies keeps the key in its own storage. |
| Stay signed in is a check box on the sign-in form, unchecked at first. | Changed on the web: the box starts checked in browsers and on phones, and the Mac OS 9 program starts it unchecked. It is also on the New account screen. It can be ticked at any time, 44 points high with its label inside what is pressed, between the password and the button. The device keeps what the player chose, checked or cleared, and that choice comes before the start. A password manager's sign-in uses the box as it stands. On a short screen, such as a phone with its keyboard up, the heading, the server's line and the hint go and the box sits beside the button. |
| The page had a Classic page link at the bottom of the panel. | Changed: the page has a link before the canvas, "Using a screen reader? The plain web pages are the accessible version.", which is the first thing the keyboard reaches and the first thing a screen reader hears. The canvas's name says the same. A link named Use the plain web pages is also in the canvas, in the header, or in a line under the header on a narrow screen, and at a table it shows itself while it has the focus. The page for browsers without WebGL has it too. It goes to the server's web site. On Mac OS 9 it opens in the default browser that Internet Config names, and it shows only while there is one and the server has told the program the site's address (macos9/README.md, Links). |
| While the site has a terms and privacy page, the sign-in screen and Settings link it. | The same. The server puts the page's address in the page's meta tag `pn-terms`, and the program shows the link only while there is one. On Mac OS 9 the program asks the server for it (`SERVICES`) and the link opens in the default browser. |
| Losing the connection shows Reconnecting and connects again. | The same. |
| | Changed: Settings has Change the password, which asks the server's questions in the browser's form. The JavaScript Play had none. |

## The lobby, the activity, the leaderboard and profiles

| The JavaScript Play | Here |
|---|---|
| Tables: yours first, then those where a person is waiting, then the bot's open tables, then the games being played, with what each player plays with under them. | The same. |
| Go to your game, Join and Watch. | The same for the five games with boards. For the other games they look disabled and explain why. |
| Start a table: the game, the rules and the players where there is a choice, the time per turn, private, and Play the bot. | The same. The rules, the players and the time are rows of choices instead of drop-down lists. |
| Games without a board carry an unfinished mark. | Changed: they carry Not in Play, look disabled and explain why. |
| Invitations with Join and Decline. | The same, and an invitation to a game without a board here explains why it can't be joined here. |
| Online now, Recent turns, the first five on the leaderboard and Elsewhere. | The same. |
| The activity: the latest 30 turns as sentences, asked every 45 seconds. | The same. |
| The leaderboard: up to 50 players in every game or in one. | The same. The game is chosen from a row of choices. |
| A profile in a window: the preferred machine, the score, games, programs, machines and recent turns, and the preferred machine set on your own. | The same. |
| Times as "5 min ago" or a date in the browser's own form. | Changed: a date is "Nov 23", from the server's clock, since the core doesn't know the browser's language. |

## A table

| The JavaScript Play | Here |
|---|---|
| The board beside a panel of players, the game's own controls, the invitation box, the notes, the table talk and the table's buttons. | Changed: the board takes the whole screen but a small margin. On a wide screen the players are in the top left corner and the table's tools and the actions in the top right, over the corners that the perspective leaves empty, and the line about the move is at the board's top edge. The camera says where the board is drawn, so the corners serve whenever the boxes stay off the drawing. Where they would cover a little of it, the board is drawn up to a fifth smaller, centered and low, until they clear it. Where the corners would still cover the board, or the actions are too tall for them, the players are in a column at the left, the tools and the actions are in a column at the right, and the board is between the two. When that column is short, the actions pack two buttons to a row and the words over them move to the left column. On a screen that is only a little wider than it is tall, such as 800 by 600, the strips take the place of the columns when they leave the board more than a seventh larger. On a tall screen the players and tools are in a slim strip over the board and the actions are in one under it, and a board with a shape of its own sits in the middle of the screen. Rummy Tile's board fills all the room between the strips or the columns and lays its tiles out for that room. |
| The game's controls in the panel, many of them lists of moves as buttons. | Changed: the actions are buttons by the board, with the usual next step primary, and moves are made on the board with the pointer or the keys. The lists of moves as buttons are left out, and screen readers hear the legal moves in the board's label. |
| The table talk and the notes in the panel. | Changed: the table talk is in a window that opens from the chat button, which shows a count of the messages that came while it was closed. The notes are left out, since the server keeps none. A line that a player wants the table to see is a chat line. |
| Lobby, Stand up or Stop watching, Resign and Classic page at the bottom of the panel. | Changed: the back button goes to the lobby, the table's menu has Stand up or Stop watching, full screen, Settings and the classic page, and Resign is in the table's menu and asks first. Backgammon's Offer to resign is a small quiet button. |
| The status over the board, such as "Turn complete: END to finish, UND to take back". | Changed: the line over the board is in plain words, such as "Done, or undo a step", and never names a request. |
| Table talk had no commands. | Changed: a line that starts with a slash goes to the server as a command (`COMMAND`), as in telnet, and the server's reply is shown to this player alone in the chat window. The Report button puts `/report ` in the line for the player to finish. |
| The JavaScript Play had no way to report or ignore a player. | New: a Report window, from the table talk in every chat mode and from a player's profile, sends the reason as `REPORTTEXT` lines and then `REPORT`, with a player's name if there is one. A profile also has Ignore and Stop ignoring (`IGNORE`), and Settings lists the ignored players with a button for each. Nobody else is told. |
| Settings had no privacy options. | New: Settings has the two privacy options of the server, `invites.known` and `stats.hidden` (`PROFILE` and `PROFILE SET`). While the server mails invitations, `PROFILE` also lists `mail.invites`, and Settings shows it as the box "Email me when someone invites me to a table", on until the player clears it. A server that does not mail leaves the box out. |
| Every drawing was done at one level of detail. | New: Settings has Graphics detail, with Low and High, and a switch named Large textures, stored with the other settings. Low is for a Bondi Blue iMac and High for 16 MB cards such as the Rage 128, and the web and the native clients start at High. Large textures makes the pictures bigger and draws the same shapes. It starts on in the web build and off in the Mac OS 9 program. A setting of Extreme, from a version that had a third step, loads as High. Low draws boards, discs, dice and shadows from pictures twice as wide and as high as before, in sheets of 512 by 256, and keeps each picture at 256 by 256 or smaller. docs/platform.md has the budgets, the numbers, the size of every texture at each step and what each step does. |
| A slow computer was not noticed. | New: after several seconds of slow frames during an animation, a window says once that the computer is drawing slowly and where to lower Graphics detail, with a choice not to be told again. It changes nothing by itself and says nothing at Low. |
| A refused chat line vanished, and a long reply from a command was cut in a toast. | Changed: a refusal (muted, only phrases, chat off) shows in the chat window, and a long reply, such as `/terms`, `/phrases` or `/ignored`, opens a window that scrolls, with a line to each `INFO`. |
| The sign-up agreement was asked as a yes or no pair. | Changed: it is a text question, and only the word yes agrees. Its explanation lines stay lines of their own and come back with each asking. Where the server offers the terms to read (`caps=tsyim` goes with `SIGNIN` and `REGISTER`), a Read the terms button answers `show`, and the `TEXT` lines open in a window that scrolls. |
| The terms page was a link. | Changed: the sign-in screen and Settings have Terms and privacy, which shows the server's text (`GET terms`) in a window that scrolls, and the link to the page stays beside it. |
| Waiting for players: invite by name or invite the bot. | The same, in a card over the board. |
| Who sat down with what, and each turn's program and machine under its move in the table talk. | The same. |
| The turn sound and "Your move" for screen readers. | The same. |
| Full screen with F or the button, Escape to leave. | The same where the browser can do it: the whole page goes full screen through the Fullscreen API, with Safari's `webkit` prefix on an iPad. Safari on an iPhone has no such API for a page, so there is no button, and the table's menu says: "To play full screen on this device, add this page to the Home Screen." A program opened from the Home Screen has no browser bars, so it has neither. |
| The server's chat mode was not read. | Changed: the program reads the mode from the greeting and asks `CHATMODE` at every table. In open mode the chat line is a real text input on the web, with the phone's keyboard, kept above the keyboard. In preset mode a button opens a scrolling list of the numbered phrases, and a tap says one (`CHAT` with its number), with no typing and no keyboard. With chat off there is no chat button. |
| The other player's turn showed its result at once for most games. | Changed: the events of a table are played back one after another by one queue, whoever made them. A Backgammon turn shows the dice tumbling, then each checker moving as its die turns gray, and the view that follows waits for the last of them. A long backlog is played faster and then not shown moving. The end of a game is announced after its last move has been played and seen. |
| The end of a game said who won, in the line over the board. | Changed: the line over the board and the screen reader's announcement are the same as before. When the player wins a game, confetti also falls over the table for three seconds, as the last move of the game is played back. It does not play when the player loses, draws, or only watches, nor when the table is opened after the game ended, and it plays once for a game. It takes no click or key, so Done and Back work while it falls. It is left out when Less motion is on in Settings, or when the browser asks for reduced motion, and the plain line says who won. It adds no sound to the one the end of a game already makes. |
| A table that filled while it opened could stay on Waiting for players. | Changed: the table is read again after its history, a waiting table is read every second, and a refused invitation reads it again. The invitation card is not shown for a table with no empty seat. |
| Leaving never resigns. | The same. |
| The pointer was the arrow, and the finger over a link. | Changed: the pointing hand is over what is pressed, such as a button, a link, a check box or a square, where the platform has one (the web), and the arrow on Mac OS 9. The open hand is over anything that can be dragged, and the closed hand is over what is dragged or held. Pieces and tiles are picked up with one click and put down with another, as well as dragged. docs/platform.md has the table. |
| A list that scrolls had a bar that only showed where it was. | Changed: the bar can be dragged, and a press beside it moves the page there. It shows only while the contents are longer than the window. |
| A list that scrolled stopped the moment the pointer was let go, and a wheel step jumped. | Changed: a list keeps moving with the speed of the drag after the finger, pen or mouse lets go, and friction slows it to a stop. A wheel that sends steps moves the list in eased steps, and the keys ease it too. The motion is the same at any frame rate. |
| The table talk stayed where it was when a line came in. | Changed: the talk opens at its newest line and follows each new line. A player who scrolls up to read is left alone, and a New messages mark at the foot takes the log to its end. |

## Settings and notifications

| The JavaScript Play | Here |
|---|---|
| Sounds and less motion, kept in this browser. | The same. |
| | New: Automatic roll and end of turn, for Backgammon, kept on this device. It is on until the player clears it. |
| 3D drawing or flat drawing on a 2D canvas. | Left out: the program draws only with OpenGL, which every browser it runs in has. |
| Notifications: turn on or off for this device, and the kinds for the account. | The same, with the service worker this program brings. |
| A page of its own on how notifications work. | Changed: the same instructions in a window. |
| The Backgammon home board's side. | The same. |
| The Grid Words and Rummy Tile colors: the parlor's presets, a color for each element and a preview. | The same. A color is set with hue, saturation and brightness sliders or as six hex digits, where the browser's color picker was. |

## Backgammon

| The JavaScript Play | Here |
|---|---|
| A wooden board with a grain, a beveled frame, two fields of felt and alternating points. | The same. |
| The bar, with the checkers on it, and the doubling cube on the bar showing 64, or on its owner's side once doubled. | The same. |
| The points' numbers along both long edges, from the player's side, mirrored with the home board on the left. | The same. |
| The trays, with borne-off checkers edge on. | The same. |
| A tall stack squeezed down to half a checker apart, then capped at nine with the hidden count on the last. | The same, by the rule in the server's design notes. A point holds five a checker apart, then closes up to fit its half of the board, down to half a checker apart. A point that fits shows no number. Past that, nine are drawn and the last one shows how many checkers it stands for, itself and the ones hidden under it, such as 5 for a point of 13. The number is never the whole count and never 1. The bar does the same, with room for eight. |
| Dice that tumble on the side of the player who rolled them, a die grayed once a step used its number, and four on doubles. | The same. |
| Checkers that fly along an arc, steps played one after another. | The same, and the other player's steps are played back one after another with their dice grayed as each is used, as above. |
| Which checkers can move ringed, and where the picked one may go as a dark dot in a light ring. | The same. |
| Drag a checker, or press it and then where it goes, and a single press on a checker with one way to go moves it. | Changed: one click picks a checker up and the next click drops it on a marked place, and press, drag and release works as well. The checker in hand is drawn lifted and follows the mouse, and a click elsewhere or Escape puts it back. A single click no longer plays a checker with one way to go. A place that both dice reach together is marked too, when every step on the way is open. A point that holds five checkers or more shows its mark as a ring around the top checker, since a mark on the board would lie under the checker that stands there. |
| Roll and Double, Take and Drop, Accept and Reject, Undo step, Confirm move and Offer to resign in the panel. | Changed: Roll, Double, Take, Drop, Accept, Reject, Undo, Done and Offer to resign are the actions by the board. |
| R rolls, U undoes, and Confirm move has no key. | Changed: R, Enter or the space bar roll at the start of a turn, U undoes, and Enter or the space bar finish the turn only once no step is left. |
| The arrow keys pick a checker, Enter picks it up, the arrows pick where and Enter moves it. | The same, and only what the arrows picked during this turn moves. |
| The dice are rolled when the player presses Roll, and a finished turn is sent when the player presses Done. The telnet front end rolls after a five-second countdown and sends a finished turn after another, and any key stops a countdown. The 8-bit programs and GameMaster have no countdown. | New: Play does what the telnet front end does. At the start of the player's turn the line over the board says "Rolling in 5 seconds. Tap or press a key to double or wait.", counts down once a second and sends the same roll that the Roll button sends. When nothing is left to play it says "Ending your turn in 5 seconds. Tap or press a key to undo." and sends the end of the turn. A click, a tap or a key anywhere stops the countdown and leaves the roll, Done and Undo to the player, and Double stays available during and after it. A stopped countdown does not start again until the turn moves on. With a cube to offer, the number shows on the dice's side of the board. The countdowns run in the program and leave the server's turn clock alone. Settings has "Automatic roll and end of turn", on until the player clears it. |

## Reversi

| The JavaScript Play | Here |
|---|---|
| A felt board with a frame, its letters and numbers, and the four marks. | The same. |
| Discs that drop and turn over one after another, outward from the disc placed. | The same. |
| The legal squares as a dark dot in a light ring, and the last move framed. | The same. |
| Press a marked square, or use the list in the panel. | Changed: the list is left out, and screen readers hear the legal moves in the board's label. |
| The arrow keys move a cursor, and Enter plays only after the arrows moved it during this turn. | The same. |
| The counts in the panel. | Changed: they are the line beside the board. |

## Grid Words

| The JavaScript Play | Here |
|---|---|
| The board in the player's colors, its premium squares named, the word squares framed and the center's star. | The same. The board's size, its center, its premium squares and the letters' values all come from the server for each table. |
| Tiles that fall into place when another player plays, and the last play framed. | Changed: the tiles of a play fly to their squares one after another, 150 ms apart, from the top edge when they are the other player's and from the rack when they are ours. A word of seven tiles takes under 1.5 seconds. The last play is framed. |
| Drag tiles to the board, or press a tile and then a square, or press a square and type. | The same. A tile picked up with a click follows the mouse until a second click puts it on a square. Escape or a click anywhere else puts it back, and a tile laid this turn is picked up and put down the same way. On a tall screen the rack's tiles are 45 percent larger than the board's squares, so that a finger can pick one. |
| The space bar turns across or down, Backspace takes the last tile back and Escape recalls them all. | The same. |
| A blank asks which letter it stands for. | The same. |
| The server scores the tiles laid as they are laid, with the points by the last tile and the words in the panel. | The same, with the words in the line beside the board. |
| Play, Recall, Shuffle, Exchange and Pass in the panel, and Enter never plays. | Changed: they are the actions by the board, and Enter still never plays. |
| A box to type a whole play, such as "h8 a WORD". | Left out: typing on the board covers it. |
| A legend of the premium squares in the panel. | Left out: the squares carry their names. |

## Cannon Fire

| The JavaScript Play | Here |
|---|---|
| The landscape side-on, the night sky with its stars and hills, and the tanks in their seats' colors with their hit points and names. | The same. |
| The wind at the top left, and the aim as dots from the muzzle. | The same. |
| Shells that follow the server's path, the burst, the crater, the damage and the tanks that fall. | The same. |
| The arrow keys aim, with Shift for steps of 5, and dragging from the tank aims. | The same. |
| Space or Enter fire only once the aim was set during this turn. | The same. |
| A Fire button on the board. | The same. |
| Sliders and number boxes for the angle and the power, and Fire, in the panel. | Changed: sliders for the angle and the power and Fire are the actions by the board. The number boxes are left out, and the keys set exact values. |
| Drive left or right with A and D, a distance slider, and marks where each drive would end. | The same, with Drive left, Drive right and the distance by the board. |

## Rummy Tile Classic

| The JavaScript Play | Here |
|---|---|
| Each set lies on a mat that the player places anywhere. The layout is kept in the browser for each table, and the server keeps only the sets' order. | The same. This machine's storage keeps the layout. |
| Quiet cues with no words on the table: a red mat for a set that isn't valid yet, a light edge for a set made or changed this turn, and dim tiles for the sets locked before your first meld. | The same. |
| Flat tiles with the number in its family's color, and a star for the joker. | The same. |
| Your rack in a tray under the table, sorted by color or by number. | The same. Sort by color and Sort by number are actions by the board. |
| Pick tiles on the rack and put them into a set or a new set. Pick a tile on the table and move it to a set, a new set or back to the rack. Pick a set and join it onto another, or split a set before a picked tile. | The same, with the pointer or the keys. |
| The board zooms, never below the size that fits the table in rows in table order, and pans. | The same, with the wheel, a pinch, the zoom buttons or + and -. 0 fits the table. The zoom buttons are in a column at the board's right edge, each 44 points square. |
| Draw or Pass, Undo, Reset and Done in the panel. | Changed: they are the actions by the board. |
| D ends a turn that is ready to count. Shift and D draw, pass or take a turn back, and a turn that would not count needs a second press. Enter and the space bar pick or place only. | The same. |
| The arrow keys move a frame over the tiles and sets. Enter or the space bar picks or places what the frame is on. Shift and the arrows move a set. N, S, R, U and O make a new set, split, return to the rack, undo and sort. | The same, and Enter or the space bar act only on what the arrows reached during this turn. |
| The table's sets and the rack read aloud for screen readers. | The same. |
| Tiles as buttons, a box to type a step such as "R7-3", and a How to play note in the panel. | Left out: the pointer and the keys cover them. |
