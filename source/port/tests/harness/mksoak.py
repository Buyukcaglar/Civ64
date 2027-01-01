"""mksoak.py - writes the soak scenario scripts of uninit.py (rule 6.6 probes).

    C:/Python314/python -B mksoak.py        (rewrites soak.script and soak-new.script here)

soak.script (S4): Load a Saved Game (CAE3540B.SAV through the first --file-answer), then from
27 s alternately Space and Enter to the focus window every 500 ms until 1500 s.
soak-new.script (S5): new-game.script up to the exit of Rome's city screen at 55 s, then the same
pattern from 58 s until 3000 s.
Each key is a keydown with its translated character and a keyup 50 ms later: Space gives no
orders to the unit that asks, Enter ends the turn at the End of Turn prompt and confirms dialogs
(IsDialogMessage's VK_RETURN).  Both runs end at the game's own exit when the human civ is
destroyed (RunEndGameSequence).  CRLF line ends, as the other scripts.
"""
import pathlib

HERE = pathlib.Path(__file__).resolve().parent


def keys(start, end):
    out = []
    t, k = start, 0
    while t < end:
        if k % 2 == 0:
            out += ["at %d keydown 20 39 20" % t, "at %d keyup 20 39" % (t + 50)]
        else:
            out += ["at %d keydown 0D 1C 0D" % t, "at %d keyup 0D 1C" % (t + 50)]
        t += 500
        k += 1
    return out


def write(name, lines):
    (HERE / name).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\r\n")


def main():
    write("soak.script", [
        "# Scenario S4 (soak; rule 6.6 probes, uninit.py; written by mksoak.py): load CAE3540B.SAV, then",
        "# from 27 s alternately Space and Enter to the focus window every 500 ms (keydown with its",
        "# translated character, then keyup): Space gives no orders to the unit that asks, Enter ends the",
        "# turn at the End of Turn prompt and confirms dialogs (IsDialogMessage VK_RETURN).",
        "hwnd 2004", "at 22000 char 6C", "at 22500 char 0D", "hwnd 0"] + keys(27000, 1500000))
    head = ["# Scenario S5 (soak from a new game; rule 6.6 probes, uninit.py; written by mksoak.py):",
            "# new-game.script up to the city screen's exit at 55 s (Start a New Game, Birth skip, setup,",
            "# leader name, Rome founded), then from 58 s alternately Space and Enter to the focus window",
            "# every 500 ms, as soak.script."]
    for line in (HERE / "new-game.script").read_text(encoding="ascii").splitlines():
        if line.startswith("# The second Settlers"):
            break
        if line.startswith("at ") and int(line.split()[1]) >= 58000:
            break
        head.append(line)
    write("soak-new.script", head + keys(58000, 3000000))


if __name__ == "__main__":
    main()
