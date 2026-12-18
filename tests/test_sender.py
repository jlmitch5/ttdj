import contextlib
import io
import unittest
from unittest.mock import call, patch
from tools import send


class OfflineSender(unittest.TestCase):
    @patch.object(send.socket, "socket")
    def test_preview_and_guards(self, socket):
        with contextlib.redirect_stdout(io.StringIO()) as log:
            send.main(["07"])
        self.assertEqual([s.split()[-1] for s in log.getvalue().splitlines()],
                         ["TTDJ-07-1", "TTDJ-07-2", "TTDJ-07-3"])
        with contextlib.redirect_stderr(io.StringIO()):
            for args in ([], ["7"], ["000"], ["ab"], ["07", "--send"],
                         ["07", "--beats"], ["--beats", "--send"]):
                with self.assertRaises(SystemExit):
                    send.main(args)
        with contextlib.redirect_stdout(io.StringIO()) as log:
            send.main(["--beats"])
        self.assertEqual(len(log.getvalue().splitlines()), 8)
        socket.assert_not_called()

    @patch.object(send.sys, "platform", "darwin")
    @patch.object(send.socket, "if_nametoindex", return_value=42)
    @patch.object(send.time, "sleep")
    @patch.object(send.socket, "socket")
    def test_simulated_send(self, socket, sleep, index):
        sock = socket.return_value.__enter__.return_value
        sock.sendto.return_value = 9
        with contextlib.redirect_stdout(io.StringIO()), patch.object(
                send.time, "monotonic", side_effect=[0, 0, 1]):
            send.main(["07", "--interface", "en7", "--send"])
        index.assert_called_once_with("en7")
        self.assertEqual(sock.method_calls, [
            call.setsockopt(send.socket.IPPROTO_IP, 25, 42),
            call.setsockopt(send.socket.SOL_SOCKET, send.socket.SO_BROADCAST, 1),
            *[call.sendto(f"TTDJ-07-{n}".encode(), ("255.255.255.255", 49152))
              for n in (1, 2, 3)]])
        self.assertEqual(sleep.call_args_list, [call(1), call(1)])

    @patch.object(send.sys, "platform", "darwin")
    @patch.object(send.socket, "if_nametoindex", return_value=42)
    @patch.object(send.time, "sleep")
    @patch.object(send.socket, "socket")
    def test_beats(self, socket, sleep, index):
        sock = socket.return_value.__enter__.return_value
        sock.sendto.return_value = 96
        with contextlib.redirect_stdout(io.StringIO()), patch.object(
                send.time, "monotonic", side_effect=[0, 0, .5, 1, 1.5, 2, 2.5, 3]):
            send.main(["--beats", "--interface", "en7", "--send"])
        index.assert_called_once_with("en7")
        self.assertEqual(sock.method_calls, [
            call.setsockopt(send.socket.IPPROTO_IP, 25, 42),
            call.setsockopt(send.socket.SOL_SOCKET, send.socket.SO_BROADCAST, 1),
            *[call.sendto(p, ("255.255.255.255", 50001)) for p in send.beat_packets()]])
        self.assertEqual(sleep.call_args_list, [call(.5)] * 7)
        for i, packet in enumerate(send.beat_packets()):
            self.assertEqual(len(packet), 96)
            self.assertEqual(packet[:11], bytes.fromhex("51 73 70 74 31 57 6d 4a 4f 4c 28"))
            self.assertEqual(int.from_bytes(packet[44:48], "big"), 2000 - i % 4 * 500)
            self.assertEqual(packet[84:], bytes.fromhex("00100000 0000 2ee0") +
                             bytes([i % 4 + 1, 0, 0, 2]))
