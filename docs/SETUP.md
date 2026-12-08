# Setting up munink

What a new owner does the first time munink turns on, or after it's moved
to a new home.

## You need

- Your home Wi-Fi name and password (2.4 GHz; munink can't use 5 GHz-only networks)
- A free 511 API key: request one at https://511.org/open-data/token and it
  arrives by email
- Your bus stop code: the 5-digit number on the sign at the stop, or on
  511.org (for example, 12345 is the 38 inbound)

## Steps

1. Turn munink on. If it hasn't been set up, the screen says "Set up munink"
   and shows a Wi-Fi name like `munink-1A2B`.
2. On your phone, join that Wi-Fi network. It has no password.
3. A setup page should open by itself. If it doesn't, open a browser and go
   to http://192.168.4.1
4. Pick your home Wi-Fi from the list (or type its name), then enter its
   password, your 511 API key, and your stop code. Tap Save.
5. munink restarts and joins your Wi-Fi. Rejoin your usual network on your
   phone. In about a minute the next bus shows on munink's screen.

## If the setup page won't open

- Go to http://192.168.4.1 directly.
- **iPhone (iOS 27 and later):** if that doesn't load either, turn off
  Connectivity Assist for the munink network. It sends traffic over
  cellular when a Wi-Fi network has no internet, which skips munink's
  setup page. Settings > Wi-Fi > tap the (i) next to `munink-XXXX` >
  turn off Connectivity Assist. You can also turn it off for every network
  under Settings > Wi-Fi > Connectivity Assist.
- **Android:** if a "This network has no internet access" message appears,
  choose to stay connected.

## Changing settings later

Setup mode can be started again over USB with the `setup` command (a
button will do this on later versions). Saved passwords and the API key
are kept unless you type new ones.
