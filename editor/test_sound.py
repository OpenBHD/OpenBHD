"""Headless WAV import, editing, history and project voice playback checks."""
import base64
import io
import struct
import tempfile
from pathlib import Path
import time
import wave

if __package__:
    from . import test_browser
else:
    import test_browser


def run():
    with tempfile.TemporaryDirectory() as name:
        tmp = Path(name)
        voice = tmp / "dialogue.wav"
        with wave.open(str(voice), "wb") as wav:
            wav.setparams((2, 2, 16000, 0, "NONE", ""))
            wav.writeframes(struct.pack("<hh", 600, -300) * 16000)
        with test_browser.browser(tmp, 1100, 700) as request:
            request("POST", "/url", {"url": "data:text/html,<body></body>"})
            def js(script, *args):
                return request("POST", "/execute/sync", {"script": script, "args": args})

            def click(key):
                js("document.querySelector('[data-'+arguments[0]+']').click()", key)
                for _ in range(80):
                    if js("return !document.querySelector('.sound h2 .window-close')?.disabled"):
                        return
                    time.sleep(.05)
                raise TimeoutError(key)

            # Stub only the document API. Run the same sound editor as a browser session.
            web = Path(__file__).with_name("web")
            titlebar = (web / "titlebar.js").read_text().replace("export function", "function")
            source = (web / "sound.js").read_text().replace("import {showDialog} from './titlebar.js'", titlebar)
            js(source.replace("export function sound", "function sound") + """
            sound({voices:[]}, async(op,args)=>{
              if(op==='voice_read')return {data:window.voice.data}
              window.voice=args
              return {voices:[args.name]}
            })
            """)
            file = js("return document.querySelector('input[type=file]')")
            request("POST", "/element/"+next(iter(file.values()))+"/value", {"text": str(voice)})
            for _ in range(80):
                if js("return !document.querySelector('[data-trim]').disabled"):
                    break
                time.sleep(.05)
            js("const a=document.querySelector('[data-a]');a.value=0.25;a.onchange()")
            for key in ("trim", "undo", "redo", "normalize", "in", "gain", "undo", "save"):
                click(key)
            assert js("return window.voice.name") == voice.name
            data = base64.b64decode(js("return window.voice.data"))
            with wave.open(io.BytesIO(data), "rb") as wav:
                assert wav.getparams()[:4] == (2, 2, 16000, 12000)
                pcm = wav.readframes(12000)
                assert pcm[:4] == bytes(4)
                assert struct.unpack("<hh", pcm[-4:]) == (29204, -14602)
            click("open")
            play = js("return document.querySelector('[data-play]')")
            request("POST", "/element/"+next(iter(play.values()))+"/click", {})
            time.sleep(.08)
            assert js("return !document.querySelector('[data-stop]').disabled")
            click("stop")
            js("document.querySelector('.sound h2 .window-close').click()")
            print("Stereo WAV import, trim, history, levels, fade, save and playback controls passed")


if __name__ == "__main__":
    run()
