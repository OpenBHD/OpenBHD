"""Check persistent mission state, BMS timing and the debugger controls on BH01."""
import base64
from pathlib import Path
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from editor import debug, diagnostics, project, test_browser


def native(game, dist):
    with tempfile.TemporaryDirectory() as tmp:
        p = project.Project(game, Path(tmp), "BH01", None, False)

        def run(op, **args):
            return debug.dispatch(p, dist, "debug_"+op, args)

        initial = run("start")
        assert initial["tick"] == 0 and initial["states"][2] == "fired"
        assert run("step", ticks=1)["tick"] == 1
        first = run("step", ticks=100, event=3, breakpoint=3, ssn=5)
        assert first["tick"] == 40 and first["breakpoint"] == 3
        assert first["log"][-1]["event"] == 3 and first["watched"]["health"] == 100
        watch = first["watched"]
        assert watch["group"] == p.m.objects[p.find(5)].group and watch["team"] == p.m.objects[p.find(5)].team
        assert "route" in watch and "waypoint" in watch
        assert run("step", ticks=0)["tick"] == 40
        img = run("capture")
        assert img == diagnostics.simulate(p, dist, True, seconds=2)
        assert run("step", ticks=0)["tick"] == 40
        second = run("step", ticks=100, event=35, breakpoint=4)
        assert second["tick"] == 100 and second["breakpoint"] == 4
        check = second["event"]
        assert check["predicates"][0]["passed"] is False and check["checked"] == 5
        assert "Complete objective 1" in check["actions"]
        for args in (dict(ticks=601), dict(ticks=-1), dict(event=4000), dict(ssn=0), dict(start=2)):
            try:
                run("step", **args)
            except ValueError:
                continue
            raise AssertionError(args)
        p.revision += 1
        try:
            run("capture")
            raise AssertionError("Accepted stale session")
        except ValueError:
            pass
        assert run("stop")["stopped"]
        # Force only the activation condition on a disposable BH17 copy.
        # The original pickup changes team, follow order and group together.
        p = project.Project(game, Path(tmp), "BH17", None, False)
        p.m.events[18].triggers.clear()
        run("start")
        try:
            pickup = run("step", ticks=1, event=18, ssn=125)
            actor = pickup["watched"]
            assert (actor["team"], actor["group"], actor["route"]) == (1, 1, 126)
            assert "Move group 26 to group 1" in pickup["event"]["actions"]
        finally:
            run("stop")
    print("BH01 tick 40 and 100 breakpoints, stalled objective, SSN 5, capture parity and stale session passed")


def browser(game, output):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        with test_browser.editor(game, tmp) as (url, _), test_browser.browser(tmp, 1440, 960) as request:
            request("POST", "/url", {"url": url})

            def js(script):
                return request("POST", "/execute/sync", {"script": script, "args": []})

            def wait(expr):
                for _ in range(180):
                    if js("return "+expr):
                        return
                    time.sleep(.1)
                raise RuntimeError(expr+" failed "+js("return document.body.innerText.slice(-700)"))

            wait("document.body.dataset.ready==='yes'")
            js("Array.from(document.querySelectorAll('#menu>button')).find(b=>b.textContent==='Tools').click()")
            js("Array.from(document.querySelectorAll('.pop button')).find(b=>b.textContent.startsWith('Mission debugger')).click()")
            js("""window.dbg=n=>document.querySelector('dialog.debugger [name="'+n+'"]')
                  window.focusEvent=n=>{let e=document.querySelector('.debugger .events');e.value=n;e.onchange()}
                  window.paused=()=>dbg('play')&&!dbg('play').disabled&&!dbg('watch').disabled""")
            wait("paused()")
            for script in ["dbg('ssn').value=5;dbg('watch').click()", "focusEvent(4)", "dbg('break').click()",
                           "focusEvent(35)", "dbg('ticks').value=150;dbg('advance').click()"]:
                js(script)
                wait("paused()")
            wait("document.querySelector('.debugger output').textContent.includes('Breakpoint hit')")
            assert js("return document.querySelector('.debugger .stats').innerText.includes('SSN 5')")
            assert js("return document.querySelector('.debugger .stats').innerText.includes('Group ')")
            assert js("return document.querySelector('.debugger .inspect').innerText.includes('Complete objective 1')")
            (output/"Debug.png").write_bytes(base64.b64decode(request("GET", "/screenshot")))
            js("dbg('play').click()")
            wait("!document.querySelector('[data-clock]').textContent.includes('Tick 100')")
            js("dbg('play').click()")
            wait("paused()")
            js("dbg('restart').click()")
            wait("paused()&&document.querySelector('[data-clock]').textContent.includes('Tick 0')")
            js("dbg('close').click()")
            js("document.getElementById('events').click()")
            wait("""document.querySelector('[aria-label="Actions template"]') !== null""")
            for name, opcode in (("Move SSN to group", 25), ("Merge groups", 17)):
                result = js("""
                    const picker = document.querySelector('[aria-label="Actions template"]')
                    picker.selectedIndex = Array.from(picker.options).findIndex(o=>o.text===%r)
                    document.querySelector('[aria-label="Add action"]').click()
                    const rows = document.querySelectorAll('.rec-row')
                    const inputs = rows[rows.length-1].querySelectorAll('input')
                    return [Number(inputs[1].value), inputs[4].title]
                """ % name)
                assert result == [opcode, "Destination group"], result
            print("Live debugger watch, break on event 4, resume, pause and restart passed")


if __name__ == "__main__":
    root = Path(sys.argv[1]).resolve()
    native(root, project.DIST if len(sys.argv)<4 else Path(sys.argv[3]))
    if len(sys.argv)>2:
        browser(root, Path(sys.argv[2]))
