"""Check native paths and Windows fallback without starting the game."""
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest import TestCase, skipIf
from unittest.mock import Mock, patch

from editor.project import Project


@skipIf(os.name == "nt", "Linux dispatch")
class Clients(TestCase):
    def test_client_paths(self):
        with TemporaryDirectory(prefix="play test ") as tmp:
            for mode in ("solo", "host", "join"):
                for client in ("BHD64", "BHD64.exe"):
                    p = SimpleNamespace(client=Path(tmp) / client, scene=0, code="BH00",
                                        launches=[], write=Mock(), root=Path(tmp),
                                        inspect=lambda: {"starts": 2})
                    p.client.touch()
                    with patch("subprocess.Popen") as start, patch("subprocess.run") as verify, \
                            patch("subprocess.check_output", return_value=b"Z:\\Game") as convert:
                        verify.return_value.returncode = 0
                        Project.play(p, 1, mode, host="127.0.0.1")
                        self.addCleanup(p.launches[0][1].cleanup)
                        args = start.call_args.args[0]
                        self.assertIn({"solo": "--playtest", "host": "--host", "join": "--join"}[mode], args)
                        self.assertIn("--validate", verify.call_args.args[0])
                        if client.endswith(".exe"):
                            self.assertEqual(args[:2], ["wine", str(p.client)])
                            self.assertEqual(convert.call_count, 2)
                        else:
                            self.assertEqual(args[0], str(p.client))
                            self.assertIn(tmp, args)
                            convert.assert_not_called()
