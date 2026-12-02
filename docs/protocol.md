# How the program speaks PARLORNET/1

The program speaks the protocol that the server's docs/protocol.md describes, over one connection that the platform opens. This page says what the core does with it. The code is in `core/pn_proto.c` and in the files that use it.

## Lines

- Every line, in both directions, is fields separated by one TAB. A field holds spaces as they are, so a name, a sign-in label or a chat line is one field. Nothing is quoted. The core cuts each line it reads at its TABs and never at a space, except for the words inside a field, which a few games read with `s_split_sp`.
- The platform hands the core one received line at a time. The first line is the greeting, `PARLORNET/1`, the server's name and the fields `AUTH=`, `SIGNUP=`, `CHAT=` and `LABEL=`. The WebSocket needs no opening line, and the server's extension sends the greeting first.
- A request line is printable ASCII and TAB, at most 127 characters. `pn_req` sends no longer line, since the server closes the connection on one. The caller of a request that is too long gets an `ERROR` reply with the code `TOOLONG` at once.
- A line that a player typed has each TAB changed to four spaces before it goes into a field (`pn_clean`). A password has 8 to 28 characters.
- A reply is any number of lines and then one line whose first field is `OK`, `ERROR`, `ASK` or `MORE`. `MORE` ends a list that has more rows. The program shows the rows it got and asks for no more. Replies come in the order of the requests, so each request has a callback in a queue.

## What the program sends

| Request | Used for |
|---|---|
| `IDENTIFY PROGRAM`, `IDENTIFY MACHINE` | Saying which browser and system it runs in, before signing in. |
| `GET motd`, `GET terms` | The message of the day, and the terms and privacy page. |
| `SERVICES` | The addresses of the parlor's web pages (`SERVICE TERMS` and `SERVICE HTTP`), asked only by a platform that has links and was not given them, such as the Mac OS 9 program. |
| `SESSION`, `SIGNIN`, `REGISTER`, `ANSWER`, `PASSWORD`, `KEY NEW`, `SIGNOUT` | Signing in and out. `SIGNIN` and `REGISTER` carry `caps=tsyim`. |
| `GAMES`, `PREFS`, `TIME`, `CHATMODE` | What the server hosts, the account's settings, the server's clock and what players may say. |
| `LIST`, `INVITATIONS`, `WHO`, `FEED`, `TOP`, `PROFILE` | The lobby, the activity, the leaderboard and profiles. |
| `NEW`, `JOIN`, `LEAVE`, `WATCH`, `INVITE` | Starting a table and taking part in it. |
| `EVENTS`, `MOVE`, `UNDO`, `END`, `RESIGN`, `CHECK` | Reading a table and playing at it. |
| `CHAT`, `COMMAND`, `REPORT`, `REPORTTEXT`, `IGNORE` | Talking, typed commands, reports and ignoring players. |

## Reading a table

A table keeps its own number, the number of the last event it has. It asks for the events after that number every second while the page shows, with `EVENTS table n kinds=* flags=MC`. The first request of a table uses `n = 0`.

- The reply is `EVENT table seq kind fields` lines, some followed by a body, and then `OK seq`. A line `EVENT table a..b -` stands for a run of events the reader does not get. A body is the number of lines that the event line names.
- The reply covers every number from `n + 1` to `seq`, once each. A reply with a gap, or with a body that has fewer lines than it names, is dropped, and the next request names the same number again. A number that is after the server's newest event (`ERROR RANGE`) means the server started over, and the table opens again from the start.
- The `RULES` body holds the game's static data, and the body of the newest `BOARD` holds the whole board. Together they are the lines that the game's `view` function reads. A table that is still waiting for players has the static data and no board.
- A `BOARD` with no body is a marker, and the table leaves its board as it is. Events with a number that the table already has are skipped, so a reply that arrives late changes nothing.
- A `TURN` event says which program and machine played a turn. Its body has the `MOVE`, `PROG` and `MACH` lines, and the table puts them under the move's line in the table talk.
- The games get each event as its kind and its fields joined by TAB, and the board as lines of fields. A game that animates its events has them played one after another, and the board that came with them waits until they are done.

## Playing

`MOVE table @n/*/MC token ...` carries a read word, so the reply holds the events after `n` and the board that follows the move. Each token of a move is its own field. A game writes its tokens with a space between them, and the table puts a TAB there. The final line is `OK`, `OK more` or `OK done`, followed by the number of the newest event. A refused move is `ERROR ILLEGAL reason`, and the table shows the reason.
