#!/usr/bin/env python3
"""The tours Dean gives: every line, and what the tour editor page needs to draw them.

Writes firmware/tama/tour_data.h (the lines, faces and highlights; what each step waits for is in
tour.cpp, step for step in the same order), tours.json (the copy, beside this file) and, with --page DIR, the editor page with its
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
  ("0a-setup-welcome", "excited", None, B, "click", "Click the knob", "Hi Pal! Merry Christmas and welcome to your new ApPal. I'll show you around."),
  ("0a-setup-welcome", "talk", None, B, "click", "Click to go on", "If you want to rawdog this thing, you can just hold A to skip any of my tours."),
  ("0b-setup-clock", "smile", (8, 95, 232, 172), B, "b", "Press B if it's right", "First, let's set the time. If it's wrong, click the knob to change it."),
  ("0c-setup-habits", "talk", (2, 46, 238, 213), B, "b", "Press B when done", "These are your trackable habits! You can turn any off now, or edit them later."),
  ("0d-setup-goals", "talk", (2, 46, 238, 213), B, "b", "Press B when done", "How much of each is right for you? Click one to change its goal."),
  ("0e-setup-hours", "smile", (30, 85, 206, 115), B, "b", "Press B: let's go!", "And these are the hours you're awake. Nothing will bother you outside of them."),
  ("hatch-reveal", "excited", None, T, "click", "Click to give it a name", "Look who's here! You two have 30 days together."),
  ("name", "think", (15, 170, 225, 213), B, "b", "Press B when done", "Turn to scroll through letters, and click to add it. A works as backspace."),
  ("23a-home-ring", "talk", (96, 88, 164, 146), B, "click", "Click for today's list", "This is your creature's Home! The cloud bubble shows what your pet needs next."),
  ("2-status", "smile", (12, 22, 228, 213), B, "click", "Click again to close", "Here you can see your habits for today. When you look after yourself, your pet does well too."),
  ("23a-home-ring", "talk", None, T, "holdright", "Hold knob and turn", "Now a trick: hold the knob down while you turn it. Clockwise moves you in closer."),
  ("23b-cycle-dash", "smile", (9, 26, 232, 68), B, "a", "Press A to go Home", "This is where you check in each day. I'll give you the full tour next time you visit."),
  ("23a-home-ring", "talk", None, T, "holdleft", "Hold knob and turn", "Now the other way. Turning counterclockwise steps back, out of the room."),
  ("12-floorplan", "excited", (28, 90, 212, 212), B, "turn", "Turn the knob", "Here's the whole house! Turn to look at each room."),
  ("12-floorplan", "talk", None, B, "a", "Press A to go Home", "A click takes you into a room. I'll be there the first time you visit each one."),
  ("23a-home-ring", "smile", None, T, "click", "Click to go on", "When the screen goes dark, click the knob to wake your ApPal. Only a click does it!"),
  ("23a-home-ring", "excited", None, T, "click", "Click to start", "That's it! Here's some cash to get you going. Have fun, you two!"),
 ]),
 ("kitchen", "Kitchen", "The first time the Kitchen is opened", [
  ("13a-kitchen", "excited", (12, 108, 230, 254), T, "turn", "Turn to pick one", "Welcome to the Kitchen! Water, food and coffee are logged here."),
  ("13a-kitchen", "talk", (6, 256, 236, 295), T, "click", "Click to log it", "Had one? Click to log it. This is just practice, so it won't count."),
  ("13d-kitchen-goal", "smile", (6, 256, 236, 295), T, "a", "Press A to undo", "Clicked by mistake? Press A while this bar is showing to undo it."),
  ("13a-kitchen", "think", None, T, "b", "Press B to edit", "Forgot to log a few? You can fix today's number too."),
  ("13c-kitchen-edit", "talk", (14, 88, 226, 213), B, "click", "Click to save", "Turn to the right number, then click to save it."),
  ("13a-kitchen", "smile", None, T, "click", "Click to finish", "That's the kitchen!"),
 ]),
 ("bathroom", "Bathroom", "The first time the Bathroom is opened", [
  ("14a-bathroom-bathe", "smile", (30, 108, 230, 254), T, "turn", "Turn to pick one", "Welcome to the bathroom. Teeth at the sink, showers in the tub."),
  ("14a-bathroom-bathe", "excited", (6, 256, 236, 295), T, "click", "Click to log it", "Click once you've done it for real. Your pet gets squeaky clean too!"),
  ("14a-bathroom-bathe", "smile", (6, 256, 236, 295), T, "a", "Press A to undo", "Clicked by mistake? Press A while this bar is showing to undo it."),
  ("14a-bathroom-bathe", "think", None, T, "b", "Press B to edit", "Forgot to log one? You can fix that here too."),
  ("14a-bathroom-bathe", "talk", (14, 88, 226, 213), B, "click", "Click to save", "Turn until it's right, then click to save it."),
 ]),
 ("bedroom", "Bedroom", "The first time the Bedroom is opened", [
  ("22a-bedroom-menu", "smile", (104, 135, 220, 254), T, "click", "Click the bed", "Heading to bed? Tuck your pet in here first or it'll get eepy!"),
  ("17b-sleep-pick", "smile", (8, 74, 232, 182), B, "a", "Press A to go back", "Turn to set how long you'll sleep, then click for good night."),
  ("22a-bedroom-menu", "talk", (54, 135, 122, 254), T, "turn", "Turn to keep looking", "The nightstand opens the wardrobe, for hats, glasses, and other fine things."),
  ("15a-bedroom-tidy", "think", (5, 150, 76, 254), T, "click", "Click to try it", "The broom is for tidying. Mess piles up here if you haven't tidied your own place."),
  ("15a-bedroom-tidy", "smile", (6, 256, 236, 295), T, "a", "Press A to undo", "Clicked by mistake? Press A while this bar is showing to undo it."),
  ("15a-bedroom-tidy", "think", None, T, "b", "Press B to edit", "Tidied earlier and forgot to log it? You can fix that too."),
  ("15a-bedroom-tidy", "talk", (14, 88, 226, 213), B, "click", "Click to save", "Turn to how long ago it was, then click to save it."),
 ]),
 ("library", "Library", "The first time the Library is opened", [
  ("22c-library-menu", "excited", (20, 58, 234, 213), B, "turn", "Turn to look around", "My favorite room! Focus timer, books, music and all your past pets."),
  ("22c-library-menu", "smile", (6, 256, 236, 295), T, "click", "Click to finish", "Click on anything to open it. I'll meet you inside."),
 ]),
 ("focus", "Focus timer", "The first time the focus timer is opened", [
  ("18a-focus", "talk", (22, 94, 218, 134), B, "click", "Click to start", "Need to lock in? Start the clock and it counts toward your goal."),
  ("18b-focus-running", "smile", (22, 94, 218, 134), B, "click", "Click to pause", "Need a break? Click to pause."),
  ("18b-focus-running", "talk", None, B, "hold", "Hold the knob down", "All done? While it's paused, hold the knob to save your time."),
  ("18a-focus", "think", (14, 50, 226, 82), B, "b", "Press B to switch", "Prefer a countdown? B switches between stopwatch and timer."),
  ("18d-timer", "smile", (22, 94, 218, 134), B, "turn", "Turn to set minutes", "Turn to choose how long, then click when you're ready."),
 ]),
 ("mybooks", "My Books", "The first time My Books is opened", [
  ("mybooks", "excited", (72, 56, 178, 212), B, "turn", "Turn to pick a book", "Welcome to your bookshelf! It holds the books you've borrowed from the library."),
  ("mybooks-borrow-tile", "excited", (72, 56, 178, 212), B, "click", "Click to go on", "This is your bookshelf! Normally, you can turn to look around, but it's empty now."),
  ("mybooks", "smile", (72, 56, 178, 212), B, "hold", "Hold the knob down", "Click opens a book. Holding returns it. This is a practice book, so it doesn't count."),
  ("mybooks-borrow-tile", "talk", (8, 36, 232, 212), B, "click", "Click to browse", "Want something new? The last spot takes you to the library."),
 ]),
 ("browse", "Borrowing books", "The first time the library is opened", [
  ("browse", "excited", (6, 30, 236, 212), B, "turn", "Turn to browse", "So many books! Turn to browse the shelves."),
  ("browse", "think", None, B, "click", "Click to go on", "Some of these look familiar?"),
  ("browse", "talk", None, B, "click", "Click to go on", "The library watches your Fable want to read list!"),
  ("browse", "smile", None, B, "click", "Click to go on", "Anything on there is usually available in a day or two."),
  ("browse", "talk", (180, 4, 238, 30), B, "b", "Press B to sort", "B changes the order they're in."),
  ("browse", "think", (2, 2, 32, 32), B, "turn", "Turn left to it", "Looking for one in particular? The magnifying glass searches."),
  ("browse", "talk", (10, 28, 88, 134), B, "click", "Click to open it", "Click a book to read about it, then again to borrow it. It arrives over Wi-Fi."),
  ("browse-detail", "smile", (6, 252, 154, 290), T, "click", "Click to finish", "You can only borrow and return books from our house."),
 ]),
 ("reader", "Reading a book", "The first time a book is opened", [
  ("reader-2-page", "smile", None, B, "b", "Press B", "Time to read! B turns to the next page."),
  ("reader-2-page", "talk", None, B, "a", "Press A", "And A turns back a page. Your place is always saved."),
  ("reader-ruler-lines", "talk", (0, 0, 240, 213), B, "turn", "Turn the knob", "Lose your line a lot? Turn the knob and a ruler follows along."),
  ("reader-2-page", "think", None, B, "click", "Click for the menu", "Clicking opens the menu: dictionary, highlighter, text size and more."),
  ("reader-dict-missing", "think", (2, 106, 238, 298), T, "a", "Press A to close it", "Clicking opens the menu: dictionary, highlighter, text size and more."),
  ("reader-2-page", "smile", None, B, "holdleft", "Hold knob and turn", "When you're done, step back out just like leaving a room. Enjoy!"),
 ]),
 ("jukebox", "Jukebox", "The first time the jukebox is opened", [
  ("29b-picker", "excited", (30, 60, 214, 212), B, "turn", "Turn to look through", "Music time! Find songs by playlist, artist or album."),
  ("29b-picker", "talk", (30, 60, 214, 212), B, "click", "Click to open", "Open a card, pick a song, and the record starts spinning."),
  ("29b-picker", "excited", None, B, "click", "Click to go on", "Your ApPal syncs to your Spotify daily!"),
  ("29b-picker", "talk", None, B, "click", "Click to go on", "You should be able to find all of your songs here."),
  ("29b-picker", "smile", (30, 60, 214, 212), B, "click", "Turn, then click", "Go on, pick a playlist, then a song!"),
  ("29d-record", "smile", None, B, "turn", "Turn for volume", "While it plays, turn for the volume and click to pause."),
  ("29d-record", "talk", None, B, "b", "Press B for the menu", "Shuffle, repeat and the queue are all in here."),
  ("29x-record-menu", "talk", (28, 42, 212, 192), B, "a", "Press A to close it", "Shuffle, repeat and the queue are all in here."),
  ("29d-record", "excited", None, B, "holdb", "Hold B down", "Hold B to skip a song. Once I'm done talking, hold A to go back one."),
  ("29d-record", "smile", None, B, "hold", "Hold the knob down", "Hold the knob to flip between the record and the cards."),
 ]),
 ("bestiary", "Bestiary", "The first time the Bestiary is opened", [
  ("27h-bestiary-pets", "smile", (8, 50, 232, 146), B, "turn", "Turn to look through", "Welcome to the bestiary! Every pet you raise gets a page here, so none are forgotten!"),
  ("27j-bestiary-species", "talk", (6, 20, 234, 48), B, "b", "Press B to switch", "B shows every creature there is. How many can you meet?"),
  ("27l-overview-top", "think", None, B, "click", "Click to finish", "Click a pet to read its whole story. Once you have two or more, you can compare them."),
 ]),
 ("checkin", "Daily check-in", "The first time a check-in is opened", [
  ("24a-ck-bleed", "smile", (6, 72, 234, 213), B, "turn", "Turn to move", "Ready to check in? There's no wrong answer, and it all stays secure on this device."),
  ("24b-ck-bleed-light", "talk", (6, 72, 234, 213), B, "click", "Click to tick it", "Click whatever fits today. Click again to untick it. This one's just practice."),
  ("24b-ck-bleed-light", "talk", None, T, "click", "Click Next", "Next takes you to the next page. There are only a few."),
  ("24e-ck-pain-card", "think", (6, 74, 234, 293), T, "a", "Press A when done", "Some answers ask a little more. Fill in what you like and leave the rest."),
  ("24f-ck-mood", "smile", None, B, "b", "Press B to save", "Not up for all of it? B saves and finishes from any page."),
 ]),
 ("cycle", "Cycle page", "The next time the cycle page is opened", [
  ("23b-cycle-dash", "talk", (9, 22, 232, 68), B, "turn", "Turn to scroll", "Start here each day with a quick check-in."),
  ("23b-cycle-dash", "smile", (9, 68, 232, 102), B, "click", "Click to open it", "Missed a day? Past days lets you fill it in later."),
  ("24i-past-days", "smile", (6, 60, 234, 213), B, "a", "Press A to go back", "Missed a day? Past days lets you fill it in later."),
  ("23b-cycle-dash", "talk", (8, 102, 232, 212), B, "turn", "Turn to scroll", "The wheel shows where you (probably) are in your cycle."),
  ("23b-cycle-dash", "talk", (4, 22, 236, 213), B, "click", "Click to go on", "The ApPal learns you as you continue to log."),
  ("23b-cycle-dash", "smile", (4, 22, 236, 213), B, "click", "Click to go on", "The more you log, the better it gets."),
  ("23b-cycle-dash", "excited", (4, 22, 236, 213), B, "click", "Click to go on", "For starters though, I imported all of your data from EmBody."),
  ("23d-cycle-dash-patterns", "think", (4, 106, 236, 294), T, "click", "Click to finish", "Here are the patterns it spots, so fewer days take you by surprise."),
 ]),
 ("outdoors", "Out the front door", "The first time you step outside", [
  ("25a3-outdoors-day", "excited", (28, 238, 212, 292), T, "turn", "Turn to look around", "Fresh air! The Carnival has games that earn coins. The Market is where you spend them."),
  ("25a3-outdoors-day", "smile", None, B, "click", "Click to go in", "Pick one and click. A takes you back to the house."),
 ]),
 ("carnival", "Carnival", "The first time the Carnival is opened", [
  ("25d-carnival", "excited", (10, 106, 232, 294), T, "b", "Press B to spin again", "Step right up! The wheel picks your game. Don't like it? You get one free re-spin."),
  ("25d-carnival", "talk", None, T, "click", "Click to finish", "Each game tells you how to play before it starts. Good luck!"),
 ]),
 ("market", "Market", "The first time the Market is opened", [
  ("26a-market", "excited", (2, 22, 238, 213), B, "turn", "Turn to walk around", "Welcome to the Market! Here you can buy your pet some clothes, and stuff for your home."),
  ("26b-shelf", "talk", (2, 22, 238, 213), B, "click", "Click to try it on", "Browse the shelf and click anything you like the look of."),
  ("26c-try", "smile", (34, 233, 206, 263), T, "click", "Put it in the basket", "Very handsome! Into the basket it goes. You can change how it fits later on."),
  ("26d-shelf-basket", "talk", (178, 22, 238, 50), B, "b", "Press B for the till", "When you're finished, B takes you to the register."),
  ("26e-till", "smile", (8, 200, 232, 292), T, "a", "Press A to leave", "Click Pay to buy it all. We're only practicing, so your coins are safe."),
 ]),
 ("wardrobe", "Wardrobe", "The first time the wardrobe is opened", [
  ("26m-wardrobe-adult", "excited", (6, 168, 234, 292), T, "turn", "Turn to pick a spot", "Dress-up time! Put items on its head, eyes, neck, and give it something to hold."),
  ("26i-wardrobe-eyes", "smile", (4, 107, 236, 293), T, "click", "Click to put it on", "Everything you own for that spot is in here."),
  ("26m-wardrobe-adult", "talk", (6, 168, 234, 292), T, "b", "Press B for the next", "Something look wonky? Press B in the wardrobe to move, resize or tilt it."),
  ("26i2-fit", "talk", (6, 206, 234, 293), T, "a", "Press A when done", "Something look wonky? Press B in the wardrobe to move, resize or tilt it."),
 ]),
 ("decorate", "Decorating", "The first time Decorate is opened", [
  ("26j2-decorate-right", "excited", (18, 24, 222, 213), B, "turn", "Turn to pick a spot", "Let's make this place yours! The arrow shows the spot you're on."),
  ("26k-home-decorated", "smile", None, B, "click", "Click to finish", "Click a spot to put something there."),
 ]),
 ("settings", "Attic (settings)", "The first time the Attic is opened", [
  ("3-settings", "talk", (12, 98, 228, 212), B, "turn", "Turn to move", "Watch your head! The Attic is where all the settings live."),
  ("3-settings", "smile", None, B, "click", "Click to finish", "Click one to change it. Look for Tutorials to see any of my tours again."),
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
    c = lambda t: json.dumps(t, ensure_ascii=True)
    h = ["// Generated by tools/tour/make_tours.py: Dean's lines. Change them there, not here.", "#pragma once",
         "#include <stdint.h>", "enum DeanFace : uint8_t { DF_EXCITED, DF_SMILE, DF_TALK, DF_THINK };",
         "struct TourLine { DeanFace face; bool top; int16_t x0, y0, x1, y1; const char *act, *say; };   // x1 = 0: nothing lit up",
         "enum TourID : uint8_t { %s, TOUR_COUNT };" % ", ".join("TOUR_" + t["id"].upper() for t in tours if t["id"] != "skip")]
    for t in tours:
        h.append("static const TourLine LINES_%s[] = {" % t["id"].upper())
        for s in t["steps"]:
            h.append("  {DF_%s, %s, %s, %s,\n   %s}," % (s["face"].upper(), "true" if s["top"] else "false",
                     ", ".join(map(str, s["spot"] or (0, 0, 0, 0))), c(s["do"]), c(s["say"])))
        h.append("};")
    h.append("static const char *const TOUR_NAMES[TOUR_COUNT] = {%s};" % ", ".join(c(t["name"]) for t in tours if t["id"] != "skip"))
    with open(os.path.join(ROOT, "firmware/tama/tour_data.h"), "w", encoding="utf-8", newline="\n") as o:
        o.write("\n".join(h) + "\n")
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
