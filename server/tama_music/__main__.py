"""Command line.

  python -m tama_music auth            one-time Spotify login (paste the redirected URL back)
  python -m tama_music run             run one sync now
  python -m tama_music serve           run forever: sync daily at SYNC_TIME (and once at start)
  python -m tama_music status          show counts and recent failures
  python -m tama_music failures        list every failed track (with Spotify ids for overrides.json)
  python -m tama_music retry [id ...]  make failed tracks try again (all, or the given ids)
  python -m tama_music books           check the Fable book lists now
"""
from __future__ import annotations

import logging
import os
import sys
import time
from datetime import datetime

from .config import Config
from .state import State
from . import sync


def _setup_logging():
    logging.basicConfig(level=os.environ.get("LOG_LEVEL", "INFO"),
                        format="%(asctime)s %(levelname)s %(message)s", datefmt="%Y-%m-%d %H:%M:%S")


def cmd_auth(cfg: Config):
    cfg.ensure_dirs()
    sp = sync.spotify_client(cfg)
    url, state = sp.auth_url()
    print("\n1) Open this link in a browser where you're logged into Spotify:\n")
    print("   " + url + "\n")
    print("2) Click Agree. The browser then tries to open 127.0.0.1 and shows an error page — that's expected.")
    print("3) Copy the WHOLE address from that error page's address bar and paste it here.\n")
    redirected = input("Paste the address: ").strip()
    sp.finish_auth(redirected, state)
    me = sp.me()
    print(f"\nLogged in as {me.get('display_name') or me.get('id')}. Token saved. You're done.")


def cmd_status(cfg: Config):
    st = State(cfg.state_dir / "state.db")
    rows = st.all()
    counts = {}
    for r in rows:
        counts[r["status"]] = counts.get(r["status"], 0) + 1
    print("tracks known:", len(rows), counts)
    fails = [r for r in rows if r["status"] == "failed"][:15]
    for r in fails:
        print(f"  FAILED {r['id']}  {r['artist']} — {r['title']}: {r['last_error']}")


def cmd_failures(cfg: Config):
    st = State(cfg.state_dir / "state.db")
    for r in st.all():
        if r["status"] in ("failed", "pending") and r["attempts"]:
            print(f"{r['id']}\t{r['status']}\t{r['error_kind'] or '-'}\t{r['attempts']}x\t"
                  f"{r['artist']} — {r['title']}\t{r['last_error']}")


def cmd_retry(cfg: Config, ids: list[str]):
    st = State(cfg.state_dir / "state.db")
    n = 0
    for r in st.all():
        if (not ids and r["status"] == "failed") or r["id"] in ids:
            st.reset(r["id"])
            n += 1
    print(f"{n} tracks will retry on the next sync")


def cmd_serve(cfg: Config):
    log = logging.getLogger("tama_music")
    run_on_start = os.environ.get("RUN_ON_START", "true").lower() in ("1", "true", "yes")
    first = True
    retry_at = None
    try:
        from . import fixes
        fixes.start(cfg)   # dashboard actions: paste a link, retry, skip, upload YouTube sign-in
        from . import fable
        fable.start(cfg)   # watch Fable book lists (every FABLE_INTERVAL_HOURS, default 24)
        from . import shelfarr
        shelfarr.start(cfg)  # request books in Shelfarr + refresh their statuses
        from . import library, loans
        library.start(cfg)   # convert the EPUB library for the Tama + publish its catalog (every 30 min)
        from . import dictionary
        dictionary.start(cfg)  # build the reader's offline dictionary once (Open English WordNet)
        from . import grimmory
        grimmory.start(cfg)    # send the Tama's progress + reading sessions to Grimmory (if connected)
        loans.write_public(cfg)
    except Exception:
        log.exception("dashboard API failed to start; syncing continues without it")
    while True:
        if not (cfg.config_dir / "spotify_token.json").exists():
            log.warning("Not logged in to Spotify yet. Open the container shell and run: "
                        "python -m tama_music auth   (checking again in 60 s)")
            try:
                cfg.ensure_dirs()
                sync.install_dashboard(cfg.public_dir)
                sync.Status(cfg).write(state="login_needed",
                                       error="Not logged in to Spotify. Run: python -m tama_music auth")
            except Exception:
                pass
            time.sleep(60)
            continue
        trigger = "startup"
        if first and run_on_start:
            first = False
        else:
            first = False
            t = sync.next_run(cfg.sync_time)
            trigger = "scheduled"
            if retry_at and datetime.fromtimestamp(retry_at) < t:
                t = datetime.fromtimestamp(retry_at)  # Spotify's limit lifts before the nightly run
                trigger = "spotify_retry"
            log.info("next sync at %s", t.strftime("%Y-%m-%d %H:%M"))
            # sleep until then, or until the dashboard's "Sync now" button wakes us
            if sync.WAKE.wait(timeout=max(1, (t - datetime.now()).total_seconds())):
                trigger = "manual"
            sync.WAKE.clear()
        retry_at = None
        try:
            retry_at = sync.run(cfg, trigger=trigger).get("spotify_retry_at")
        except Exception:
            log.exception("sync failed — will try again at the next scheduled time")


def main(argv: list[str]) -> int:
    _setup_logging()
    cfg = Config()
    cmd = argv[0] if argv else "serve"
    if cmd == "auth":
        cmd_auth(cfg)
    elif cmd == "run":
        print(sync.run(cfg))
    elif cmd == "serve":
        cmd_serve(cfg)
    elif cmd == "status":
        cmd_status(cfg)
    elif cmd == "failures":
        cmd_failures(cfg)
    elif cmd == "retry":
        cmd_retry(cfg, argv[1:])
    elif cmd == "books":
        from . import fable
        print(fable.check(cfg))
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
