#!/usr/bin/env python3
"""The tours Dean gives: every line, and what the tour editor page needs to draw them.

Writes tours.json (the copy, beside this file) and, with --page DIR, the editor page with its
pictures (from the emulator's test shots), Dean's faces and the device's small font.
Fields of a step: id, shot, face, spot (x0 y0 x1 y1 or None), top (box at the top), key, do, say."""
import base64, io, json, os, re, shutil, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SHOTS = os.path.join(ROOT, "tools/emu/tama/shots")
B, T = 0, 1   # Dean's box at the bottom or the top

TOURS = [
 ("welcome", "Welcome tour", "The first time it's switched on after a Fresh start", [
  ("0a-setup-welcome", "excited", None, B, "click", "Click the knob", "Hi, I'm Dean! Welcome to your new Tama. I'll show you around."),
  ("0a-setup-welcome", "talk", None, B, "click", "Click to go on", "Rather explore on your own? Hold A to skip any of my tours."),
  ("0b-setup-clock", "talk", (30, 95, 226, 172), B, "b", "Press B if it's right", "First, the clock. If it's wrong, click the knob to change it."),
  ("0c-setup-habits", "smile", (2, 50, 238, 210), B, "b", "Press B when done", "These are the habits your pet cares about. Turn to one and click to switch it."),
  ("0d-setup-goals", "talk", (2, 50, 238, 210), B, "b", "Press B when done", "How much of each is right for you? Click one to change its goal."),
  ("0e-setup-hours", "smile", (30, 85, 206, 115), B, "b", "Press B: let's go!", "And these are the hours you're awake. Reminders stay quiet outside them."),
  ("hatch-reveal", "excited", None, T, "click", "Click to give it a name", "Look who's here! You two have 30 days together."),
  ("name", "think", (15, 170, 225, 214), B, "b", "Press B when done", "What's its name? Turn for a letter, click to add it, A to rub one out."),
  ("23a-home-ring", "talk", (96, 88, 164, 146), B, "click", "Click for today's list", "This is Home. The cloud shows what your pet would like you to do next."),
  ("2-status", "smile", (14, 90, 228, 212), B, "click", "Click to close it", "Your habits for today. When you look after yourself, your pet does well too."),
  ("23a-home-ring", "talk", None, T, "holdright", "Hold knob, turn right", "Now a trick: hold the knob down while you turn it. Right moves in closer."),
  ("23b-cycle-dash", "smile", (9, 26, 232, 68), B, "a", "Press A to go Home", "This is where you check in each day. I'll show you how next time you visit."),
  ("23a-home-ring", "talk", None, T, "holdleft", "Hold knob, turn left", "Now the other way. Turning left steps back, out of the room."),
  ("12-floorplan", "excited", (28, 90, 212, 212), B, "turn", "Turn the knob", "Here's the whole house! Turn to look at each room."),
  ("12-floorplan", "talk", None, B, "a", "Press A to go Home", "A click takes you into a room. I'll be there the first time you visit each one."),
  ("23a-home-ring", "excited", None, T, "click", "Click to start", "That's it! Here are 50 coins to get you going. Have fun, you two!"),
 ]),
 ("kitchen", "Kitchen", "The first time the Kitchen is opened", [
  ("13a-kitchen", "excited", (30, 180, 215, 256), T, "turn", "Turn to pick one", "Welcome to the Kitchen! Water, food and coffee are logged here."),
  ("13a-kitchen", "talk", (6, 256, 236, 299), T, "click", "Click to log it", "Had one? Click to log it. This is just practice, so it won't count."),
  ("13d-kitchen-goal", "smile", (6, 256, 236, 299), T, "a", "Press A to undo", "Clicked by mistake? Press A while this bar is showing."),
  ("13a-kitchen", "think", None, B, "b", "Press B to edit", "Forgot to log a few? You can fix today's number too."),
  ("13c-kitchen-edit", "talk", (14, 92, 226, 213), B, "click", "Click to save", "Turn to the right number, then click. That's the Kitchen!"),
 ]),
 ("bathroom", "Bathroom", "The first time the Bathroom is opened", [
  ("14a-bathroom-bathe", "smile", (30, 165, 230, 256), T, "turn", "Turn to pick one", "Teeth at the sink, showers in the tub."),
  ("14a-bathroom-bathe", "excited", (6, 256, 236, 299), T, "click", "Click to log it", "Click once you've done it for real. Your pet gets squeaky clean too!"),
 ]),
 ("bedroom", "Bedroom", "The first time the Bedroom is opened", [
  ("22a-bedroom-menu", "smile", (104, 185, 220, 256), T, "click", "Click the bed", "Heading to bed? Tuck your pet in here first."),
  ("17b-sleep-pick", "talk", (28, 78, 216, 182), B, "a", "Press A to go back", "Turn to set how long you'll sleep, then click for good night."),
  ("22a-bedroom-menu", "talk", (70, 195, 108, 256), T, "turn", "Turn to keep looking", "The nightstand opens the wardrobe, for hats and other fine things."),
  ("15a-bedroom-tidy", "think", (5, 150, 60, 215), T, "click", "Click to try it", "The broom is for tidying. Mess piles up here until you've tidied your own place."),
 ]),
 ("library", "Library", "The first time the Library is opened", [
  ("22c-library-menu", "excited", (84, 54, 156, 70), B, "turn", "Turn to look around", "My favourite room! Focus timer, books, music and all your past pets."),
  ("22c-library-menu", "smile", (6, 256, 236, 299), T, "click", "Click to finish", "Click on anything to open it. I'll meet you inside."),
 ]),
 ("focus", "Focus timer", "The first time the focus timer is opened", [
  ("18a-focus", "talk", (22, 98, 212, 134), B, "click", "Click to start", "Got something to get on with? Start the clock and it counts toward your goal."),
  ("18b-focus-running", "smile", (22, 98, 212, 134), B, "click", "Click to pause", "Need a break? Click to pause."),
  ("18b-focus-running", "talk", None, B, "hold", "Hold the knob down", "All done? While it's paused, hold the knob to save your time."),
  ("18a-focus", "think", (10, 54, 166, 82), B, "b", "Press B to switch", "Prefer a countdown? B switches between stopwatch and timer."),
  ("18d-timer", "smile", (22, 98, 212, 134), B, "turn", "Turn to set minutes", "Choose how long, then click when you're ready."),
 ]),
 ("mybooks", "My Books", "The first time My Books is opened", [
  ("mybooks", "excited", (72, 58, 178, 212), B, "turn", "Turn to pick a book", "Your bookshelf! It holds the books you've borrowed."),
  ("mybooks", "talk", (72, 58, 178, 212), B, "hold", "Hold the knob down", "Click opens a book. Holding returns it. This is practice, so it stays put."),
  ("mybooks-borrow-tile", "smile", (72, 58, 178, 212), B, "click", "Click to browse", "Want something new? The last spot takes you to the big library."),
 ]),
 ("browse", "Borrowing books", "The first time the big library is opened", [
  ("browse", "excited", (6, 26, 236, 212), B, "turn", "Turn to browse", "So many books! Turn to walk along the shelves."),
  ("browse", "talk", (190, 4, 238, 30), B, "b", "Press B to sort", "B changes the order they're in."),
  ("browse", "think", (2, 2, 30, 32), B, "turn", "Turn left to it", "Looking for one in particular? The magnifying glass searches."),
  ("browse-detail", "smile", (8, 254, 150, 292), T, "click", "Click to finish", "Click a book to read about it, then again to borrow it. It arrives over Wi-Fi."),
 ]),
 ("reader", "Reading a book", "The first time a book is opened", [
  ("reader-2-page", "smile", None, B, "b", "Press B", "Time to read! B turns to the next page."),
  ("reader-2-page", "talk", None, B, "a", "Press A", "And A turns back a page. Your place is always saved."),
  ("reader-ruler-lines", "talk", (2, 82, 238, 124), B, "turn", "Turn the knob", "Lose your line a lot? Turn the knob and a ruler follows along."),
  ("reader-dict-missing", "think", (2, 110, 238, 298), T, "click", "Click for the menu", "Clicking opens the menu: dictionary, highlighter, text size and more."),
  ("reader-2-page", "smile", None, B, "holdleft", "Hold knob, turn left", "When you're done, step back out just like leaving a room. Enjoy!"),
 ]),
 ("jukebox", "Jukebox", "The first time the jukebox is opened", [
  ("29b-picker", "excited", (34, 66, 214, 212), B, "turn", "Turn to look through", "Music time! Find songs by playlist, artist or album."),
  ("29b-picker", "talk", (34, 66, 126, 106), B, "click", "Click to open it", "Open a card, pick a song, and the record starts spinning."),
  ("29d-record", "smile", None, B, "turn", "Turn for volume", "While it plays, turn for the volume and click to pause."),
  ("29x-record-menu", "talk", (28, 88, 210, 212), B, "b", "Press B for the menu", "Shuffle, repeat and the queue are all in here."),
  ("29d-record", "smile", None, B, "hold", "Hold the knob down", "Hold the knob to flip between the record and the cards."),
 ]),
 ("bestiary", "Bestiary", "The first time the Bestiary is opened", [
  ("27h-bestiary-pets", "smile", (8, 50, 232, 146), B, "turn", "Turn to look through", "Every pet you raise gets a page here, so none are forgotten."),
  ("27j-bestiary-species", "excited", (8, 24, 232, 48), B, "b", "Press B to switch", "B shows every creature there is. How many can you meet?"),
  ("27l-overview-top", "talk", None, B, "click", "Click to finish", "Click a pet to read its whole story. Two or more, and you can compare them."),
 ]),
 ("checkin", "Daily check-in", "The first time a check-in is opened", [
  ("24a-ck-bleed", "smile", (6, 76, 230, 212), B, "turn", "Turn to move", "Ready to check in? There's no wrong answer, and it all stays on this device."),
  ("24b-ck-bleed-light", "talk", (152, 74, 230, 126), B, "click", "Click to tick it", "Click whatever fits today. Click again to untick it. This one's just practice."),
  ("24b-ck-bleed-light", "talk", (152, 236, 230, 292), T, "click", "Click Next", "Next takes you to the next page. There are only a few."),
  ("24e-ck-pain-card", "think", None, T, "a", "Press A when done", "Some answers ask a little more. Fill in what you like and leave the rest."),
  ("24f-ck-mood", "smile", (6, 74, 236, 212), B, "b", "Press B to save", "Not up for all of it? B saves and finishes from any page."),
 ]),
 ("cycle", "Cycle page", "The next time the cycle page is opened", [
  ("23b-cycle-dash", "talk", (9, 26, 232, 68), B, "turn", "Turn to scroll", "Start here each day with a quick check-in."),
  ("24i-past-days", "smile", (4, 64, 236, 212), B, "a", "Press A to go back", "Missed a day? Past days lets you fill it in later."),
  ("23b-cycle-dash", "talk", (8, 106, 232, 212), B, "turn", "Turn to scroll", "The wheel shows where you are in your cycle. The more you log, the better it gets."),
  ("23d-cycle-dash-patterns", "think", (4, 174, 228, 294), T, "click", "Click to finish", "And here are the patterns it spots, so fewer days take you by surprise."),
 ]),
 ("outdoors", "Out the front door", "The first time you step outside", [
  ("25a3-outdoors-day", "excited", (28, 242, 216, 294), T, "turn", "Turn to look around", "Fresh air! The Carnival has games that earn coins. The Market is where they go."),
  ("25a3-outdoors-day", "smile", None, B, "click", "Click to go in", "Pick one and click. A takes you back to the house."),
 ]),
 ("carnival", "Carnival", "The first time the Carnival is opened", [
  ("25d-carnival", "excited", (20, 248, 232, 299), T, "b", "Press B to spin again", "Step right up! The wheel picks your game. Don't like it? You get one more spin."),
  ("25e-maths-pre", "talk", (10, 236, 230, 288), T, "click", "Click to finish", "Each game tells you how to play before it starts. Good luck!"),
 ]),
 ("market", "Market", "The first time the Market is opened", [
  ("26a-market", "excited", (8, 24, 168, 66), B, "turn", "Turn to walk around", "Welcome to the Market! Clothes for your pet, and things for your home."),
  ("26b-shelf", "talk", (4, 38, 126, 158), B, "click", "Click to try it on", "Browse the shelf and click anything you like the look of."),
  ("26c-try", "smile", (34, 236, 206, 290), T, "click", "Put it in the basket", "Very handsome! Into the basket it goes."),
  ("26d-shelf-basket", "talk", (196, 24, 238, 50), B, "b", "Press B for the till", "When you're finished, B takes you to the till."),
  ("26e-till", "smile", (4, 170, 236, 294), T, "a", "Press A to leave", "Click Pay to buy it all. We're only practising, so your coins are safe."),
 ]),
 ("wardrobe", "Wardrobe", "The first time the wardrobe is opened", [
  ("26m-wardrobe-adult", "excited", (6, 170, 236, 294), T, "turn", "Turn to pick a spot", "Dress-up time! Head, eyes, neck, and something to hold."),
  ("26i-wardrobe-eyes", "smile", (6, 74, 236, 200), B, "click", "Click to put it on", "Everything you own for that spot is in here."),
  ("26i2-fit", "talk", (6, 208, 236, 296), T, "b", "Press B for the next", "Hat a bit wonky? Press B in the wardrobe to move, resize or tilt it."),
 ]),
 ("decorate", "Decorating", "The first time Decorate is opened", [
  ("26j2-decorate-right", "excited", (18, 26, 216, 94), B, "turn", "Turn to pick a spot", "Let's make it yours! The arrow shows the spot you're on."),
  ("26k-home-decorated", "smile", None, T, "click", "Click to finish", "Click a spot to put something there. Wallpaper and flooring come last."),
 ]),
 ("settings", "Attic (settings)", "The first time the Attic is opened", [
  ("3-settings", "talk", (12, 98, 226, 212), B, "turn", "Turn to move", "Mind your head! The Attic is where all the settings live."),
  ("3-settings", "smile", (12, 98, 226, 134), B, "click", "Click to finish", "Click one to change it. Look for Tutorials to see any of my tours again."),
 ]),
 ("skip", "The skip question", "When you hold A during any tour", [
  ("13a-kitchen", "think", None, B, "ask", "No, keep going|Yes, skip it", "Skip this tour? You can see it again in the Attic, under Tutorials."),
 ]),
]


def font():
    src = open(os.path.join(ROOT, "firmware/tama/fonts_data.h"), encoding="utf-8").read()
    arr = lambda n: [int(v) for v in re.search(n + r"\[\d*\] = \{([^}]*)\}", src).group(1).split(",") if v.strip()]
    return {"w": arr("SMALL_W"), "o": arr("SMALL_O"), "b": arr("SMALL_B"), "rows": 14}


def main():
    tours = [dict(id=i, name=n, when=w, steps=[
        dict(id="%s-%d" % (i, k + 1), shot=s[0], face=s[1], spot=s[2], top=bool(s[3]), key=s[4], do=s[5], say=s[6])
        for k, s in enumerate(st)]) for i, n, w, st in TOURS]
    f = font()
    wide = lambda t: sum(f["w"][ord(c) - 32] for c in t)
    n = 0
    for t in tours:
        for s in t["steps"]:
            lines, cur = 1, ""
            for word in s["say"].split():
                nxt = (cur + " " + word).strip()
                if wide(nxt) > 150: lines, cur = lines + 1, word
                else: cur = nxt
            if (s["key"] != "ask" and lines > 4) or max(map(wide, s["do"].split("|"))) > 140:
                print("TOO LONG", s["id"], lines, s["say"])
            if not os.path.exists(os.path.join(SHOTS, s["shot"] + ".png")): print("NO SHOT", s["shot"])
            n += 1
    with open(os.path.join(HERE, "tours.json"), "w", encoding="utf-8", newline="\n") as o:
        json.dump(tours, o, indent=1)
    print(len(tours), "tours,", n, "steps")
    if "--page" in sys.argv:
        d = sys.argv[sys.argv.index("--page") + 1]
        os.makedirs(d, exist_ok=True)
        pics = {}
        def pic(name, im):
            o = io.BytesIO()
            im.save(o, "PNG", optimize=True)
            pics[name] = "data:image/png;base64," + base64.b64encode(o.getvalue()).decode()
        for s in sorted({s["shot"] for t in tours for s in t["steps"]}):
            pic("shots/%s.png" % s, Image.open("%s/%s.png" % (SHOTS, s)).convert("RGB").quantize(128))
        for k in ("excited", "smile", "talk", "think"):
            pic("faces/%s.png" % k, Image.open(os.path.join(ROOT, "tools/art/guide", k + ".png")))
        json.dump({"tours": tours, "font": f, "pics": pics}, open(d + "/data.json", "w"))
        shutil.copy(os.path.join(HERE, "editor.html"), d + "/index.html")


main()
