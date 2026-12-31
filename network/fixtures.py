"""Exercise a discovery executable using synthetic files and one loopback responder."""
import pathlib
import socket
import struct
import subprocess
import sys
import tempfile

# Response fields measured separately on 1.4.0.20. No private packet data.
CASES = [
    ("10101c01", 17, 1, 0, 1, "Deathmatch  Dedicated  0 of 16"),
    ("10101c00", 16, 1, 1, 1, "Team Deathmatch  Dedicated  0 of 15"),
    ("11111d00", 14, 1, 1, 0, "Team Deathmatch  1 of 14"),
    ("10101d01", 5, 1, 2, 1, "Cooperative  Dedicated  0 of 4"),
    ("11101d01", 4, 1, 2, 0, "Cooperative  1 of 4"),
    ("10111c01", 4, 1, 2, 1, "Cooperative  Dedicated  0 of 3"),
]


def packet(case):
    header, slots, occupants, mode, dedicated, _ = case
    data = bytearray(288)
    data[4:8] = bytes.fromhex(header)
    struct.pack_into("<II", data, 36, slots, occupants)
    data[44:48] = b"Test"
    struct.pack_into("<III", data, 268, mode, dedicated, 0x01040014)
    return data


def offline(command):
    # Use a relative path so the same invocation works under Wine.
    with tempfile.TemporaryDirectory(dir=".") as folder:
        path = pathlib.Path(folder) / "reply.bin"
        for case in CASES:
            path.write_bytes(packet(case))
            text = subprocess.check_output([*command, "--decode", str(path)], text=True, timeout=15)
            assert text.strip() == case[-1] + "  Test", text
        path.write_bytes(packet(CASES[0]) + b"x")
        result = subprocess.run([*command, "--decode", str(path)], capture_output=True, timeout=15)
        assert result.returncode == 1
    print("Six offline reply fixtures passed")


def loopback(command):
    # Bind before starting the client. Never probe a pre-existing service.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as server:
        server.bind(("127.0.0.1", 17479))
        server.settimeout(12)
        with subprocess.Popen([*command, "--host", "127.0.0.1", "--coop"],
                              stdout=subprocess.PIPE, text=True) as client:
            try:
                request, peer = server.recvfrom(1024)
                assert peer[0] == "127.0.0.1"
                assert request == bytes.fromhex(
                    "a0f188ce 10101800 00000000 00000000 00000000 00000000 04000100")
                invalid = packet(CASES[3])
                server.sendto(invalid[:287], peer)
                server.sendto(invalid + bytes(1200), peer)
                server.sendto(packet(CASES[0]), peer)
                server.sendto(packet(CASES[4]), peer)
                text, _ = client.communicate(timeout=12)
                assert client.returncode == 0 and text.startswith("127.0.0.1 "), text
                assert text.strip().endswith("ms  Cooperative  1 of 4  Test"), text
            finally:
                if client.poll() is None:
                    client.kill()
    print("Loopback request and filtered listing passed")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("Usage: python3 fixtures.py [wine] PATH_TO_CLI")
    offline(sys.argv[1:])
    loopback(sys.argv[1:])
