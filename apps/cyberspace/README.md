# Cyberspace

Cyberspace is a foreground terminal client for the Cyberspace social network.
It provides feeds and threads, notifications, C-Mail, cIRC, journal notes,
bookmarks and watched threads, guilds, topics, profiles, and settings.
Cyberspace content must not be supplied to an AI system. The app is for
human-operated use under the Cyberspace API terms for personal clients.

## Install

Requires SolarOS 4.19.8 or newer on an ESP32-S3 with PSRAM, the Playground
and `cc` packages, a network connection, and a terminal with at least
36 columns and 13 rows.

With Playground runtime migration support, installing the C version removes
the Python copy from mounted storage after the C build and installation succeed.
Sign in again after upgrading.

On earlier firmware, use `u` to uninstall Cyberspace 1.1.0 before refreshing.
If you already refreshed, install the C version, then move the legacy
`playground/python/cyberspace` directory out of `playground/python` on the
volume where it was installed. The shell command will then launch the C version.

```text
playground refresh
playground install cyberspace
playground run cyberspace
```

Playground builds `build/cyberspace.elf` during installation. The app also
appears as the `cyberspace` shell command.

## Sign in

Use Up, Down, or Tab to move between Email, Password, Remember login, and
Login. The password is masked and discarded after submission. Create an
account at [cyberspace.online](https://cyberspace.online).

Remembered login is opt-in. The app stores the email and refresh token in
plaintext in `session.json` in the app directory. Select **Use saved login**
to use it or **Forget saved login** to delete it. Logout also clears it.
Updates and reinstalls can remove this file.

The client uses a persistent HTTPS connection to `api.cyberspace.online`.
C-Mail and cIRC load bounded message history and open one HTTPS Firebase
event stream using the Firebase database URL supplied at sign-in. These
connections use SolarOS certificate validation with redirects disabled.

## Navigate

- Ctrl-Left and Ctrl-Right switch tabs. Arrow keys or `j`/`k` move through
  lists and scroll readers. Page Down or Right fetches the next page when
  available. Left returns to the first page.
- Enter opens the selected item. Escape goes back. `q` exits from list or
  reading views. `R` reloads the current list from its first page.
- From the feed, use `/` to search or `n` to write an entry. In a thread,
  `r` replies, `b` bookmarks, `w` toggles the watch, `l` copies the link,
  and `m` opens actions for the selected entry or reply.
- From Bookmarks, `w` opens watched threads. The footers show actions
  available in other views. Edit and delete actions are available for your
  own content. Reports and deletes require confirmation.
- The UTF-8 multiline editor uses Enter for a newline, Ctrl-S or Ctrl-D to
  submit, and Escape to cancel. Entries, replies, and notes can contain up
  to 32,768 UTF-8 bytes.

## Chat

The composer stays at the bottom of a C-Mail conversation or cIRC room.
Enter sends, Left and Right move the cursor, and printable keys stay in the
composer. Use Page Up, Page Down, or Ctrl-O to browse history. Ctrl-R
reconnects the stream, Ctrl-U opens the room user list, and Ctrl-G opens
message actions. Use message actions to reveal a spoiler or copy an
attachment URL. C-Mail renders messages in left- and right-aligned boxes.
cIRC uses compact rows. Attachments are shown as labeled URLs.
Unix timestamps are displayed in the SolarOS time zone, with UTC as a fallback.
