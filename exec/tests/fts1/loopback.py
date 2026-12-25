"""Run two local JSexec mailers with private Synchronet configurations and spools."""

import binascii
import json
import os
from pathlib import Path
import select
import shutil
import socket
import struct
import subprocess
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[3]
JSEXEC = os.environ.get("JSEXEC", "jsexec")
SBBSECHO = os.environ.get("SBBSECHO")
ECHOCFG = os.environ.get("ECHOCFG")
SEXPOTS = os.environ.get("SEXPOTS")

LISTENER = """
var listener = new Socket();
if (!listener.bind(0, "127.0.0.1") || !listener.listen())
    throw new Error(listener.error_str);
var ready = new File("ready");
if (!ready.open("wx")) throw new Error("Cannot announce test port");
ready.writeln(listener.local_port);
ready.close();
var client = {socket:listener.accept()};
listener.close();
load("fts1mailer.js");
"""

PACKET = """
load("fts1/bytes.js");
load("fts1/convert.js");
var packet = FTS1Legacy.buildPacket([{kind:"NetMail", origin:"1:999/1@fidonet",
    destination:"1:999/2@fidonet", toUser:"Sysop", fromUser:"Mailer",
    subject:"Loopback", timestamp:time(), messageText:"Test message body\\n",
    additionalKludgeLines:[]}], {origin:"1:999/1", destination:"1:999/2",
    offsetSeconds:0, packetPassword:"PKTPASS"});
var out = new File("../out/03e70002.out");
if (!out.open("wxb") || !out.write(FTS1Bytes.string(packet)))
    throw new Error("Cannot queue packet");
out.close();
"""


class MailerTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="fts1-loopback-")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.caller, self.answer = (self.root / name for name in ("caller", "answer"))
        for n, home in enumerate((self.caller, self.answer), 1):
            for name in ("ctrl", "data", "temp", "node1", "out", "in", "secure", "netmail"):
                (home / name).mkdir(parents=True)
            ctrl = home / "ctrl"
            (ctrl / "main.ini").write_text(
                f"[node_dir]\n1=../node1/\n[dir]\ndata=../data/\nexec={ROOT}/exec/\nlogs=../data/\n")
            (ctrl / "msgs.ini").write_text(
                f"[FidoNet]\naddr_list=1:999/{n}\nnetmail_dir=../netmail/\n")
            for name in ("chat.ini", "file.ini", "xtrn.ini", "../node1/node.ini"):
                (ctrl / name).touch()
            shutil.copyfile(ROOT / "ctrl/text.dat", ctrl / "text.dat")
            (ctrl / "sbbsecho.ini").write_text(
                "BinkleyStyleOutbound=true\nInbound=../in\nSecureInbound=../secure\n"
                "Outbound=../out\nAreaFile=../data/areas.bbs\n"
                f"[node:1:999/{3-n}]\nPacketPwd=PKTPASS\n")
            (home / "data/areas.bbs").touch()
        (self.answer / "ctrl/accept.js").write_text(LISTENER)

    @staticmethod
    def runtime(home):
        ctrl = home / "ctrl"
        return dict(cwd=ctrl, env=dict(os.environ, SBBSCTRL=str(ctrl), HOME=str(home)),
                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def run_js(self, home, *args):
        return subprocess.run([JSEXEC, *args], timeout=30, **self.runtime(home))

    def wizard(self, *answers, zone=1):
        return subprocess.run(
            [JSEXEC, "-r", 'var setup = load({}, "fts1/setup.js");'
             'writeln(setup.configure(Number(argv[0]), "1:999/2").join("\\n"));', str(zone)],
            input="\n".join(answers) + "\n", timeout=15, **self.runtime(self.caller))

    def test_init_fidonet(self):
        # Run the full initializer without downloads, DNS queries or messages.
        script = """
            var advanced = argv[0] === "advanced" || argv[0] === "bbsdev";
            var zone = argv[1];
            var ui = {
                resolve_ip:function() { return "127.0.0.1"; },
                deny:function(s) {
                    if (/^Configure advanced/.test(s)) {
                        print("Advanced option offered");
                        return !advanced;
                    }
                    return false;
                },
                confirm:function(s) {
                    return !/^(Download|Add |Create|Send|Please|Import|Install|Route)/.test(s);
                },
                prompt:function(s) {
                    if (/hub's address/.test(s)) return zone + ":999/2";
                    if (/^Network name/.test(s)) return "bbsdev";
                    if (/hostname/.test(s)) return "localhost";
                    if (/e-mail/.test(s)) return "sysop@example.org";
                    if (/Password/.test(s)) return "secret";
                    if (/name/.test(s)) return "Test";
                    throw new Error(s);
                }
            };
            load(ui, "init-fidonet.js", zone);
        """
        ctrl = self.caller / "ctrl"
        with (ctrl / "sbbsecho.ini").open("a") as f:
            f.write("[domain:fidonet]\nZones=1\nDNSSuffix=binkp.net\n"
                    "[domain:other]\nZones=42\nDNSSuffix=example.org\n")
        for mode, zone in (("basic", "1"), ("other", "42"), ("bbsdev", "885"), ("advanced", "1")):
            with self.subTest(mode=mode):
                answers = "y\n\nn\nn\nn\nn\n\ny\n" if mode == "bbsdev" else "n\ny\n\nn\n\ny\n"
                result = subprocess.run(
                    [JSEXEC, "-r", script, mode, zone], input=answers,
                    timeout=15, **self.runtime(self.caller))
                self.assertEqual(result.returncode, 0, result.stdout)
                self.assertIn("setup completed successfully", result.stdout)
                self.assertIn("Advanced option offered", result.stdout)
                self.assertIn("up-to-date nodelist", result.stdout)
                if mode == "bbsdev":
                    self.assertIn("bbsdev mailer readiness checks", result.stdout)
                    self.assertIn("[domain:bbsdev]\nZones=885", (ctrl / "sbbsecho.ini").read_text())
                self.assertEqual("FidoNet Policy 4.07 readiness checks" in result.stdout, mode == "advanced")
                self.assertEqual("MailOnlyUTC=09:00-10:00" in (ctrl / "sbbsecho.ini").read_text(),
                                 mode == "advanced", result.stdout)
                self.assertFalse((ctrl / "fts1.ini").exists())
                self.assertFalse((ctrl / "services.ini").exists())

    def mailer_setup(self, *answers, link="1:999/2"):
        return subprocess.run(
            [JSEXEC, "init-fidonet.js", "-mailer", link],
            input="\n".join(answers) + "\n", timeout=15, **self.runtime(self.caller))

    def test_wizard_uncompressed(self):
        self.nodelist("MN", "Archive=ZIP", opt_in=False)
        ctrl = self.caller / "ctrl"
        echo = ctrl / "sbbsecho.ini"
        nodes = ctrl / "nodes"
        nodes.write_text(nodes.read_text().replace(",2,Test", "Pvt,2,Test"))
        before = echo.read_bytes()
        for change, save in (("n", "y"), ("y", "n"), ("y", "y")):
            result = self.wizard("n", change, "n", "n", "n", "n", "", save)
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertIn("lists MN", result.stdout)
            self.assertIn("Host 1:999/0@fidonet", result.stdout)
            if change == save == "y":
                self.assertEqual(echo.read_bytes(), before.replace(b"Archive=ZIP", b"Archive=None"))
            else:
                self.assertEqual(echo.read_bytes(), before)

    def test_wizard_othernet(self):
        ctrl = self.caller / "ctrl"
        (ctrl / "msgs.ini").write_text("[FidoNet]\naddr_list=1:999/1,885:123/4\n")
        echo = ctrl / "sbbsecho.ini"
        with echo.open("a") as f:
            f.write("[domain:fidonet]\nZones=1\nNodeList=nodes\n"
                    "[node:885:123/2@bbsdev]\nBinkpHost=localhost\n")
        (ctrl / "services.ini").write_text("[BINKP]\nPort=24554\nCommand=binkit.js\n")
        target = "885:123/2@bbsdev"
        before = echo.read_bytes()
        result = self.mailer_setup("y", "nodes", link=target)
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn("separate nodelist", result.stdout)
        self.assertEqual(before, echo.read_bytes())
        result = self.mailer_setup("y", "", "y", "n", "BBSLIST", "BBSLIST.Z*", "BBSLIST.???", "",
                                   "y", "y", "n", "y", "testpass", "n", "N", "y",
                                   "y", "", "bbs.example.org", "n", "y", "BBS", "City", "Sysop", link=target)
        self.assertEqual(result.returncode, 0, result.stdout)
        for value in ("up-to-date bbsdev nodelist", "IFC", "ITN", "IMI", "modem", "missing",
                      "Draft member entry for 885:123/4", "Proposed bbsdev nodelist"):
            self.assertIn(value, result.stdout)
        for value in ("Policy 4.07", "Configure local Zone Mail Hour", "09:00-10:00"):
            self.assertNotIn(value, result.stdout)
        config = echo.read_text()
        for value in ("[domain:fidonet]\nZones=1\nNodeList=nodes", "[domain:bbsdev]\nZones=885",
                      "NodeList=../fido/nodelist/bbsdev/NODELIST", "FTS1Fallback=true"):
            self.assertIn(value, config)
        self.assertNotIn("binkp.net", config)
        self.assertNotIn("MailOnlyUTC", config)
        self.assertIn("[node:" + target + "]", (ctrl / "fts1.ini").read_text())
        tick = (ctrl / "tickit.ini").read_text()
        self.assertIn('[BBSLIST]', tick)
        self.assertIn('"domain":"bbsdev"', tick)
        self.assertIn('../fido/nodelist/bbsdev/archive/', tick)
        # Revisit by zone alone. An old edition copied today is still stale.
        (self.caller / "fido/nodelist/bbsdev/NODELIST").write_text(";A bbsdev 2001 day 001:00000\n")
        result = self.mailer_setup("n", "n", "n", "", "y", link="885:123/2")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("STALE", result.stdout)
        self.assertEqual(echo.read_text(), config)

    def test_othernet_imi_listing(self):
        ctrl = self.caller / "ctrl"
        (ctrl / "msgs.ini").write_text("[FidoNet]\naddr_list=885:123/4\n")
        (self.caller / "text").mkdir()
        (self.caller / "text/name.can").write_text("ftn\n")
        (ctrl / "mailproc.ini").write_text(
            "[BinkIT-IMI]\nCommand=binkit-imi.js %r\nTo=ftn@example.org\nPassThru=false\n")
        with (ctrl / "sbbsecho.ini").open("a") as f:
            f.write("[domain:fidonet]\nZones=1\nNodeList=nodes\n"
                    "[domain:bbsdev]\nZones=885\nNodeList=bbslist\n"
                    "[BinkP]\nIMIAddress=ftn@example.org\n[node:885:123/2]\nBinkpHost=localhost\n")
        (ctrl / "nodes").write_text("Zone,1,Zone,City,Operator,-Unpublished-,9600,CM\n")
        for state in ("missing", "stale", "current"):
            with self.subTest(state=state):
                if state == "stale":
                    (ctrl / "bbslist").write_text(";A bbsdev 2001 day 001:00000\n")
                if state == "current":
                    (ctrl / "bbslist").write_text("Zone,885,Zone,City,Operator,-Unpublished-,9600,CM\n")
                result = self.mailer_setup("n", "n", "n", "n", "", "y", link="885:123/2")
                self.assertEqual(result.returncode, 0, result.stdout)
                self.assertEqual("IMI:ftn@example.org" in result.stdout, state == "current", result.stdout)
                self.assertEqual("before advertising IMI" in result.stdout, state != "current")

    def test_wizard_wrong_network(self):
        ctrl = self.caller / "ctrl"
        echo = ctrl / "sbbsecho.ini"
        with echo.open("a") as f:
            f.write("[domain:bbsdev]\nZones=885\n[node:885:123/2]\nBinkpHost=localhost\n")
        before = echo.read_bytes()
        result = self.mailer_setup(link="885:123/2")
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn("local address for bbsdev", result.stdout)
        result = self.mailer_setup(link="885:123/2@fidonet")
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn("zone assignment", result.stdout)
        self.assertEqual(before, echo.read_bytes())

    def test_wizard_listing(self):
        ctrl = self.caller / "ctrl"
        service = ("[BINKP]\nEnabled=true\nPort=24554\nCommand=binkit.js\n"
                   "[FTS1-Mailer]\nEnabled=true\nPort=60179\nCommand=fts1mailer.js\n")
        (ctrl / "services.ini").write_text(service)
        (ctrl / "fts1.ini").write_text("[Mailer]\nAllowUnknown=true\n")
        result = self.mailer_setup("n", "n", "n", "N", "y", "y", "", "y", "65536", "60000",
                                   "example.org:IBN", "mail.example.org", "n", "y",
                                   "Test BBS", "Here, ON", "Test Sysop")
        self.assertEqual(result.returncode, 0, result.stdout)
        flags = "CM,INA:mail.example.org,IBN,IFC:60000"
        self.assertIn("Suggested flags\n" + flags, result.stdout)
        self.assertIn(",1,Test_BBS,Here_ON,Test_Sysop,-Unpublished-,300," + flags, result.stdout)
        self.assertEqual((ctrl / "services.ini").read_text(), service)
        self.assertNotIn("ITN", result.stdout.partition("Suggested flags")[2])
        result = self.mailer_setup("n", "n", "n", "N", "y", "n", "n", "y", "1-555-010-0000", "",
                                   "n", "BBS", "Here", "Sysop")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn(",1,BBS,Here,Sysop,1-555-010-0000,9600\n", result.stdout)

    def test_wizard_legacy_binkit_listener(self):
        ctrl = self.caller / "ctrl"
        (ctrl / "msgs.ini").write_text("[FidoNet]\naddr_list=885:1/1\n")
        with (ctrl / "sbbsecho.ini").open("a") as file:
            file.write("[domain:bbsdev]\nZones=885\n[node:885:1/2@bbsdev]\nBinkpHost=localhost\n")
        services = ctrl / "services.ini"
        legacy = "[BinkIT]\nPort=24554\nOptions=NO_HOST_LOOKUP\nCommand=binkit.js\n"
        for config, flags in (
            (legacy, "IBN"),
            (legacy + "Enabled=false\n", None),
            (legacy.replace("NO_HOST_LOOKUP", "TLS"), None),
            (legacy + "[BINKP]\nCommand=binkit.js\nPort=24554\n", "IBN"),
            (legacy + "[BINKP]\nCommand=binkit.js\nPort=24554\nEnabled=false\n", "IBN"),
        ):
            with self.subTest(config=config):
                services.write_text(config)
                result = self.mailer_setup("n", "n", "", "y", link="885:1/2")
                self.assertEqual(result.returncode, 0, result.stdout)
                if flags:
                    self.assertIn("Suggested flags\n" + flags + "\n", result.stdout)
                else:
                    self.assertIn("No public inbound mail route identified", result.stdout)
                self.assertEqual(services.read_text(), config)

    def test_wizard_flags_only(self):
        ctrl = self.caller / "ctrl"
        (ctrl / "services.ini").write_text(
            "[BINKP]\nEnabled=true\nPort=30000\nCommand=binkit.js\n"
            "[FTS1-Mailer]\nEnabled=true\nPort=60179\nCommand=fts1mailer.js\n")
        with (ctrl / "sbbsecho.ini").open("a") as file:
            file.write("[BinkP]\nIMIAddress=local@example.org\n")
        for suffix in ("9999", "1.4", "0"):
            (ctrl / "msgs.ini").write_text(f"[FidoNet]\naddr_list=1:999/{suffix}\n")
            result = self.mailer_setup("n", "n", "n", "", "y")
            self.assertEqual(result.returncode, 0, result.stdout)
            flags = result.stdout.partition("Suggested flags\n")[2].splitlines()[0]
            self.assertIn("IBN:30000", flags)
            for flag in ("CM", "IFC", "IMI", "ITN"):
                self.assertNotIn(flag, flags)
            self.assertNotIn("Draft member entry", result.stdout)

    def test_wizard_imi(self):
        ctrl = self.caller / "ctrl"
        (self.caller / "text").mkdir()
        names = self.caller / "text/name.can"
        # A negative match stops name.can processing before later entries.
        # The stock list contains !~ and older installations can also have it.
        original = b"existing\r\n!~\r\nother\r\n"
        names.write_bytes(original)
        names.chmod(0o600)
        mailproc = ctrl / "mailproc.ini"
        mailproc.write_text("[MailAuth]\nCommand=mailauth.js\n[ListServer]\nTo=listserver, listserv\n")
        self.nodelist("CM,IMI:ftn@example.net", "BinkpAllowPlainText=false", opt_in=False)
        choices = ("n", "n", "n", "n", "n", "RE", "y", "y", "y", "y",
                   "invalid", "local@example.org", "MYBUNDLE")
        before = {p:p.read_bytes() for p in ctrl.glob("*.ini")}
        result = self.mailer_setup(*choices, "n")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("unchanged", result.stdout)
        self.assertEqual(before, {p:p.read_bytes() for p in ctrl.glob("*.ini")})
        self.assertEqual(names.read_bytes(), original)
        stage = names.with_name("name.can.new")
        stage.write_bytes(b"another update")
        result = self.mailer_setup(*choices, "y")
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn("name.can.new", result.stdout)
        self.assertEqual(stage.read_bytes(), b"another update")
        self.assertEqual(names.read_bytes(), original)
        self.assertEqual(before, {p:p.read_bytes() for p in ctrl.glob("*.ini")})
        stage.unlink()
        result = self.mailer_setup(*choices, "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("FTS fallback on, IMI fallback on", result.stdout)
        self.assertIn("Suggested flags\nIMI:local@example.org", result.stdout)
        self.assertEqual(names.read_bytes(), b"local\r\n" + original)
        self.assertEqual(names.stat().st_mode & 0o777, 0o600)
        self.assertFalse(stage.exists())
        self.assertIn("To=listserver, listserv", mailproc.read_text())
        for value in ("[BinkIT-IMI]", "Command=binkit-imi.js %r", "To=local@example.org", "PassThru=false"):
            self.assertIn(value, mailproc.read_text())
        echo = (ctrl / "sbbsecho.ini").read_text()
        for value in ("BinkpAllowPlainText=false", "IMIAddress=local@example.org",
                      "HonorNodeList=true", "FTS1Fallback=true",
                      "IMIFallback=true", "IMISubject=MYBUNDLE"):
            self.assertIn(value, echo)
        self.assertNotIn("FTS1Modem", echo)
        self.assertFalse((ctrl / "recycle").exists())
        self.assertFalse((self.caller / "data/mail.shd").exists())
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"mail")
        result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
        self.assertEqual(result.returncode, 0, result.stdout)
        (header, _), = self.queued_imi()
        self.assertEqual(header["subject"], "MYBUNDLE")

    def test_wizard_existing_processor(self):
        ctrl = self.caller / "ctrl"
        (self.caller / "text").mkdir()
        self.nodelist("IMI:ftn@example.net", "BinkpTLS=true", opt_in=False)
        mailproc = ctrl / "mailproc.ini"
        for entry in ("[Other]\nTo=other, local", "[BinkIT-IMI]\nCommand=custom.js"):
            mailproc.write_text(entry + "\n")
            before = (ctrl / "sbbsecho.ini").read_bytes()
            result = self.mailer_setup("n", "n", "n", "n", "n", "e", "n", "n", "y", "local@example.org", "y")
            self.assertNotEqual(result.returncode, 0, result.stdout)
            self.assertIn("mailproc.ini", result.stdout)
            self.assertEqual(mailproc.read_text(), entry + "\n")
            self.assertEqual(before, (ctrl / "sbbsecho.ini").read_bytes())
            self.assertFalse((self.caller / "text/name.can").exists())

    def test_wizard_advanced(self):
        ctrl = self.caller / "ctrl"
        shutil.copyfile(ROOT / "ctrl/fts1.ini.example", ctrl / "fts1.ini.example")
        with (ctrl / "sbbsecho.ini").open("a") as f:
            f.write("SessionPwd=protected\n[node:1:999/3]\nBinkpPoll=false\n")
        (ctrl / "services.ini").write_text("[BINKP]\nPort=12345\nEnabled=true\n")
        result = self.wizard("y", "", "n", "y", "25:00-26:00", "", "y", "y", "y",
                             "y", "00123", "70000", "60000", "y", "y", "y", "", "/dev/example",
                             "", "ATZ", "ATD", "ATDT%s", "", "y", zone=2)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertNotIn("00123", result.stdout)
        self.assertIn("02:30-03:30", result.stdout)
        self.assertIn("enabled on TCP 60000", result.stdout)
        self.assertIn("sexpots.ini", result.stdout)
        echo = (ctrl / "sbbsecho.ini").read_text()
        self.assertIn("MailOnlyUTC=02:30-03:30", echo)
        self.assertIn("NodeList=../fido/nodelist/NODELIST", echo)
        self.assertIn("SessionPwd=protected", echo)
        self.assertIn("BinkpPoll=false", echo)
        for key in ("HonorNodeList", "FTS1Fallback", "FTS1Modem"):
            self.assertIn(key + "=true", echo.split("[node:1:999/3]")[0])
        services = (ctrl / "services.ini").read_text()
        self.assertIn("Port=12345", services)
        self.assertIn("Command=fts1mailer.js", services)
        self.assertIn("Port=60000", services)
        fts = (ctrl / "fts1.ini").read_text()
        self.assertIn("Password=00123", fts)
        self.assertNotIn("protected", fts)
        self.assertIn("AllowUnknownFreq=false", fts)
        self.assertIn("Dial=ATDT%s", fts)
        self.assert_default_denials(fts)
        probe = self.run_js(self.caller, "fts1mailer.js", "-P")
        self.assertEqual(probe.returncode, 0, probe.stdout)
        before = {p:p.read_bytes() for p in ctrl.glob("*.ini")}
        result = self.wizard("n", "n", "n", "n", "", "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(before, {p:p.read_bytes() for p in ctrl.glob("*.ini")})

    def test_wizard_combined_steps(self):
        ctrl = self.caller / "ctrl"
        (self.caller / "text").mkdir()
        self.nodelist("CM,IBN,IFC", opt_in=False)
        (ctrl / "services.ini").write_text("[BINKP]\nEnabled=true\nCommand=binkit.js\nPort=24554\n")
        pots = ctrl / "sexpots.ini"
        pots.write_text("[COM]\nPort=/dev/example\n")
        result = self.mailer_setup(
            "n", "y", "", "y", "y", "y", "y", "00256", "60000", "y", "y",
            "y", "sexpots", "", "", "", "ATDT%s", "REPTSN",
            "y", "y", "y", "y", "ftn@example.org", "",
            "y", "n", "y", "y", "n", "n",
            "", "y", "n", "n",
            str(pots), "y", "y", str(Path(shutil.which(JSEXEC)).resolve()), "", "y",
            "y", "", "y", "", "mail.example.org", "y", "n", "y", "Example BBS", "City", "Sysop")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertNotIn("00256", result.stdout)
        self.assertIn(",1,Example_BBS,City,Sysop,-Unpublished-,300,"
                      "CM,INA:mail.example.org,IBN,IFC:60000,IMI:ftn@example.org", result.stdout)
        self.assertIn("Script=fts1answer.js", pots.read_text())
        self.assertIn("StatusPort=15200", pots.read_text())
        self.assertIn("InhibitStaleModem=true", (ctrl / "sbbsecho.ini").read_text())
        self.assertIn("To=ftn@example.org", (ctrl / "mailproc.ini").read_text())
        self.assertEqual(self.run_js(self.caller, "fts1mailer.js", "-P").returncode, 0)

    def assert_default_denials(self, config):
        example = (ROOT / "ctrl/fts1.ini.example").read_text()
        for key in ("DenyCountryCodes", "DenyNumberPrefixes"):
            expected, = [line for line in example.splitlines() if line.startswith(key + " = ")]
            self.assertIn(expected.replace(" = ", "="), config.splitlines())

    def test_wizard_high_cost_template(self):
        ctrl = self.caller / "ctrl"
        self.nodelist("CM,IBN", opt_in=False)
        example = ROOT / "ctrl/fts1.ini.example"
        shutil.copyfile(example, ctrl / example.name)
        result = self.mailer_setup("n", "n", "n", "n", "n", "t", "", "y", "y",
                                   "", "", "", "n", "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        actual = (ctrl / "fts1.ini").read_text()
        self.assert_default_denials(actual)
        self.assertNotIn("Enabled=true", actual)

        # An explicit edit, including an empty list, survives another run.
        for countries, prefixes in (("44", "-"), ("", "")):
            result = self.mailer_setup("n", "n", "n", "n", "n", "t", "", "y",
                                       "", countries, prefixes, "n", "y")
            self.assertEqual(result.returncode, 0, result.stdout)
            lines = (ctrl / "fts1.ini").read_text().splitlines()
            self.assertIn("DenyCountryCodes=44", lines)
            self.assertIn("DenyNumberPrefixes=", lines)

    def test_wizard_policy_budget(self):
        ctrl = self.caller / "ctrl"
        self.nodelist("CM,IBN", opt_in=False)
        result = self.mailer_setup("n", "y", "", "n", "n", "n", "pt",
                                   "y", "y", "2", "25:00-26:00", "02:30-03:30", "n",
                                   "y", "y", "y", "y", "7", "y", "y", "1234", "1,44", "44", "1876",
                                   "y", "", "-1", "0.025", "", "600", "1.00", "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        echo = (ctrl / "sbbsecho.ini").read_text()
        self.assertNotIn("[FidoNet]", echo)
        root = echo.split("[", 1)[0].splitlines()
        for line in ("MailOnlyUTC=09:00-10:00", "VerifyMailOnly=true", "Zone2MailUTC=02:30-03:30",
                     "TraceTransitPing=true", "NodeListMaxDays=7", "InhibitStaleModem=true"):
            self.assertIn(line, root, result.stdout)
        for line in ("PLZ=true", "CRC=true"):
            self.assertIn(line, echo, result.stdout)
        self.assertNotIn("FTS1Modem", echo)
        self.assertIn("StrictFTS5006=true", (ctrl / "tickit.ini").read_text())
        config = (ctrl / "fts1.ini").read_text()
        for line in ("AllowCountryCodes=1,44", "DenyCountryCodes=44", "DenyNumberPrefixes=1876",
                     "RateProvider=fixed", "FixedRatePerMinute=0.025", "BillingIncrement=60",
                     "MaxCallSeconds=600", "MaxDailyCost=1.00"):
            self.assertIn(line, config)
        result = self.mailer_setup("n", "n", "n", "n", "n", "T", "", "n", "y", "voipms",
                                   "api@example.org", "1", "0.02", "", "0.50", "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("dedicated API password", result.stdout)
        config = (ctrl / "fts1.ini").read_text()
        for line in ("Username=api@example.org", "Route=1", "RateProvider=voipms",
                     "MaxRatePerMinute=0.02", "MaxDailyCost=0.50", "AllowCountryCodes=1,44"):
            self.assertIn(line, config)
        self.assertNotIn("Enabled=true", config)

    def test_wizard_sexpots_answer(self):
        ctrl = self.caller / "ctrl"
        config = ctrl / "sexpots.ini"
        original = "[COM]\nPort=/dev/example\n[SIP]\nEnabled=false\n"
        config.write_text(original)
        with (ctrl / "fts1.ini").open("w") as file:
            file.write("[Modem]\nTransport=sexpots\nEnabled=true\nStatusPort=15300\nDataPort=15301\n")
        choices = ("n", "n", "n", "s", str(config), "y", "y", str(Path(shutil.which(JSEXEC)).resolve()),
                   "15", "y")
        result = self.mailer_setup(*choices, "n")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(config.read_text(), original)
        result = self.mailer_setup(*choices, "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        for line in ("[Callout]", "Interface=127.0.0.1", "StatusPort=15300", "DataPort=15301",
                     "[Answer]", "Script=fts1answer.js", "Timeout=25", "Enabled=true", "Port=/dev/example"):
            self.assertIn(line, config.read_text(), result.stdout)
        self.assertIn("AllowUnknown=true", (ctrl / "fts1.ini").read_text())
        self.assertIn("AnswerTimeout=15", (ctrl / "fts1.ini").read_text())
        self.assertFalse((ctrl / "services.ini").exists())

    def test_wizard_sexpots(self):
        ctrl = self.caller / "ctrl"
        result = self.wizard("y", "", "n", "n", "y", "y", "n", "n", "y", "sexpots",
                             "15300", "15300", "15301", "601", "5", "ATX3DT%s", "", "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        config = (ctrl / "fts1.ini").read_text()
        for line in ("Enabled=true", "Transport=sexpots", "StatusPort=15300", "DataPort=15301",
                     "BusyTimeout=5", "Dial=ATX3DT%s"):
            self.assertIn(line, config)
        self.assertNotIn("Device=", config)
        self.assertIn("FTS1Modem=true", (ctrl / "sbbsecho.ini").read_text())

    def test_reinstall_binkit(self):
        ctrl = self.caller / "ctrl"
        with (ctrl / "sbbsecho.ini").open("a") as f:
            f.write("GroupHub=fidonet\nBinkpPoll=false\n")
        (ctrl / "services.ini").write_text(
            "[BINKP]\nPort=30000\n[FTS1-Mailer]\nEnabled=false\nPort=60000\n")
        result = self.run_js(self.caller, "-r", 'writeln(load({}, "install-binkit.js"));')
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("BinkIT installed successfully", result.stdout)
        self.assertIn("BinkpPoll=false", (ctrl / "sbbsecho.ini").read_text())
        services = (ctrl / "services.ini").read_text()
        self.assertIn("Port=30000", services)
        self.assertIn("[FTS1-Mailer]\nEnabled=false\nPort=60000", services)

    def test_wizard_service_disabled(self):
        ctrl = self.caller / "ctrl"
        result = self.wizard("n", "n", "y", "n", "", "n", "n", "", "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        services = (ctrl / "services.ini").read_text()
        self.assertIn("Port=60179", services)
        self.assertIn("Enabled=false", services)
        self.assertIn("AllowUnknown=false", (ctrl / "fts1.ini").read_text())
        self.assertNotIn("FTS1Fallback", (ctrl / "sbbsecho.ini").read_text())

    def test_wizard_cancel(self):
        ctrl = self.caller / "ctrl"
        before = {p:p.read_bytes() for p in ctrl.glob("*.ini")}
        result = self.wizard("y", "", "n", "y", "", "y", "n", "n", "", "n")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("unchanged", result.stdout)
        self.assertEqual(before, {p:p.read_bytes() for p in ctrl.glob("*.ini")})
        self.assertFalse((self.caller / "fido").exists())

    @unittest.skipUnless(shutil.which("unzip"), "requires the configured unzip command")
    def test_wizard_tickit(self):
        from zipfile import ZipFile
        ctrl = self.caller / "ctrl"
        with (ctrl / "sbbsecho.ini").open("a") as f:
            f.write("[archive:ZIP]\nSig=504B\nSigOffset=0\nUnpack=unzip -ojC %f -d %s\n")
        result = self.wizard("y", "", "y", "n", "", "", "", "", "n", "y", "n", "n", "", "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("cmd=?tickit.js", (ctrl / "xtrn.ini").read_text())
        nodelist = self.caller / "fido/nodelist/NODELIST"
        nodelist.write_bytes(b"old")
        body = b"Zone,1,Zone,City,Sysop,-Unpublished-,9600,CM\r\n"
        crc = binascii.crc_hqx(body, 0)

        def edition(day, year):
            return f";A Liste {year} / jour {day:03}:{crc:05}\r\n".encode() + body + b"\x1a"

        current = edition(365, 2025)
        newer = edition(1, 2026)
        stage = nodelist.with_suffix(".new")

        def deliver(number, data, expected, folder="secure", source=2):
            inbound = self.caller / folder
            archive = f"NODELIST.Z{number:02}"
            with ZipFile(inbound / archive, "w") as z:
                z.writestr("NODELIST.001", data)
            (inbound / "list.tic").write_text(
                f"Area NODELIST\nFrom 1:999/{source}\nFile {archive}\nDesc Nodelist\n")
            result = self.run_js(self.caller, "tickit.js")
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertEqual(nodelist.read_bytes(), expected, result.stdout)

        deliver(1, current, b"old", folder="in")
        deliver(2, current, b"old", source=3)
        deliver(3, current, current)
        deliver(4, newer.replace(b"City", b"Town"), current)
        deliver(5, body, current)
        stage.write_bytes(b"busy")
        deliver(6, newer, current)
        self.assertEqual(stage.read_bytes(), b"busy")
        stage.unlink()
        deliver(7, newer, newer)
        deliver(8, current, newer)
        self.assertFalse(stage.exists())

    def test_tickit_required_fields(self):
        ctrl = self.caller / "ctrl"
        self.nodelist("CM")
        store = self.caller / "archive"
        store.mkdir()
        inbound = self.caller / "secure"
        payload = inbound / "FILE.ZIP"
        payload.write_bytes(b"test data")
        tic = inbound / "file.tic"
        fields = ["Area TEST", "Origin 1:999/3", "From 1:999/2", "File FILE.ZIP",
                  f"Crc {binascii.crc32(payload.read_bytes()):08x}",
                  "Path 1:999/2 1415567298 test", "Seenby 1:999/2@fidonet"]

        def process(lines, expected, strict=True):
            (ctrl / "tickit.ini").write_text(
                f"StrictFTS5006={strict}\n[TEST]\nPath=../archive/\n")
            tic.write_text("\r\n".join(lines) + "\r\n")
            result = self.run_js(self.caller, "tickit.js")
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertEqual((store / payload.name).exists(), expected, result.stdout)
            self.assertEqual(payload.exists(), not expected)
            return result.stdout

        for path in ("1:999/1", "1:999/1.0@FIDONET 1415567298 Mon", " 1:999/1 1415567298"):
            self.assertIn("Circular path", process(fields + ["Path " + path], False, False))
        for i in range(len(fields)):
            self.assertIn("FTS-5006", process(fields[:i] + fields[i+1:], False))
        self.assertIn("FTS-5006", process(fields + ["Path 1:999/2 invalid"], False))
        process(fields + ["Seenby 1:999/1.2", "Extra retained"], True)

    def test_tickit_nodediff(self):
        from zipfile import ZipFile

        def edition(day, body):
            crc = binascii.crc_hqx(body, 0)
            header = f";A FidoNet Nodelist for Friday -- Day number {day:03} : {crc:05}\r\n"
            return header.encode() + body + b"\x1a"

        def header(data):
            return data[:data.index(b"\n") + 1]

        ctrl = self.caller / "ctrl"
        with (ctrl / "sbbsecho.ini").open("a") as f:
            f.write("[archive:ZIP]\nSig=504B\nSigOffset=0\nUnpack=unzip -ojC %f -d %s\n")
        result = self.wizard("y", "", "y", "y", "", "", "", "", "n", "y", "n", "n", "", "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn('"nodediff":true', (ctrl / "tickit.ini").read_text())
        target = self.caller / "fido/nodelist/NODELIST"
        stage = target.with_suffix(".new")
        zone = b"Zone,1,Zone,City,Sysop,-Unpublished-,9600,CM\r\n"
        before = edition(360, zone + b";S old\r\n;S end\r\n")
        after = edition(2, zone + b";S caf\x82\r\n;S end\r\n")
        diff = (header(before) + b"D1\r\nA1\r\n" + header(after) +
                b"C1\r\nD1\r\nA1\r\n;S caf\x82\r\nC1\r\n\x1a")

        def deliver(data, expected, folder="secure", source=2, packed=False):
            inbound = self.caller / folder
            name = "NODEDIFF.Z02" if packed else "NODEDIFF.002"
            if packed:
                with ZipFile(inbound / name, "w") as z:
                    z.writestr("NODEDIFF.002", data)
            else:
                (inbound / name).write_bytes(data)
            payload = (inbound / name).read_bytes()
            (inbound / "update.tic").write_text(
                f"Area NODEDIFF\nFrom 1:999/{source}\nFile {name}\nDesc Difference\n")
            result = self.run_js(self.caller, "tickit.js")
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertEqual(target.read_bytes() if target.exists() else None, expected, result.stdout)
            # Local processing must leave the payload intact for downstream links.
            archived = target.parent / "archive" / name
            self.assertEqual(archived.read_bytes(), payload, result.stdout)
            archived.unlink()

        deliver(diff, None)
        target.write_bytes(before)
        deliver(diff, before, folder="in")
        deliver(diff, before, source=3)
        stage.write_bytes(b"busy")
        deliver(diff, before)
        self.assertEqual(stage.read_bytes(), b"busy")
        stage.unlink()
        damaged = before.replace(b"old", b"bad")
        target.write_bytes(damaged)
        deliver(diff, damaged)
        target.write_bytes(before)
        for invalid in (diff.replace(b"caf", b"cat"), diff[:-5], diff.replace(b"D1", b"X1"),
                        diff.replace(b"C1", b"C0"), diff.replace(b"D1", b"D9999999999"),
                        diff.replace(b"A1", b"A99"), diff + b"junk\r\n",
                        header(before) + b"D4\r\nA2\r\n" + edition(2, b";S no nodes\r\n")):
            deliver(invalid, before)
            self.assertFalse(stage.exists())
        # D32768 would consume this entire base but exceeds FTS-5000's limit.
        large = edition(360, zone + b";S line\r\n" * 32766)
        target.write_bytes(large)
        deliver(header(large) + b"D32768\r\nA4\r\n" + after, large)
        target.write_bytes(before)
        deliver(diff, after)
        deliver(diff, after)  # Repeated delivery has the wrong base header.
        if shutil.which("unzip"):
            target.write_bytes(before)
            deliver(diff, after, packed=True)
        self.assertFalse(stage.exists())

    @unittest.skipUnless(os.environ.get("NODEDIFF_TEST_DIR") and shutil.which("unzip"),
                         "requires published weekly ZIP archives and unzip")
    def test_published_nodediff(self):
        """Run the hub's unmodified ZIPs through TickIT and compare with its full editions."""
        from zipfile import ZipFile

        folder = Path(os.environ["NODEDIFF_TEST_DIR"])
        def uncompressed(archive):
            with ZipFile(archive) as z:
                name, = (n for n in z.namelist() if n.upper().startswith(archive.stem + "."))
                return z.read(name)

        lists = {}
        for archive in folder.glob("NODELIST.Z??"):
            data = uncompressed(archive)
            lists[data.split(b"\r\n", 1)[0]] = archive
        ctrl = self.caller / "ctrl"
        with (ctrl / "sbbsecho.ini").open("a") as f:
            f.write("TicFilePwd=LOCAL\n[archive:ZIP]\nSig=504B\nSigOffset=0\nUnpack=unzip -ojC %f -d %s\n")
        result = self.wizard("y", "", "y", "y", "DIFFZIP", "NODEDIFF.Z*", "", "", "n", "y", "n", "n", "", "y")
        self.assertEqual(result.returncode, 0, result.stdout)
        target = self.caller / "fido/nodelist/NODELIST"
        inbound = self.caller / "secure"
        archives = sorted(folder.glob("NODEDIFF.Z??"))
        self.assertTrue(archives, "No NODEDIFF.Z?? files")
        for archive in archives:
            with self.subTest(archive=archive.name):
                base = uncompressed(archive).split(b"\r\n", 1)[0]
                self.assertIn(base, lists, "Missing matching base edition")
                target.write_bytes(uncompressed(lists[base]))
                shutil.copyfile(archive, inbound / archive.name)
                (inbound / "update.tic").write_text(
                    f"Area DIFFZIP\nFrom 1:999/2\nFile {archive.name}\nDesc Update\nPw LOCAL\n")
                result = self.run_js(self.caller, "tickit.js")
                self.assertEqual(result.returncode, 0, result.stdout)
                expected = uncompressed(folder / ("NODELIST" + archive.suffix))
                self.assertNotEqual(base, expected.split(b"\r\n", 1)[0])
                self.assertEqual(target.read_bytes(), expected, result.stdout)

    def test_syncterm_export(self):
        ctrl = self.caller / "ctrl"
        nodes = ctrl / "nodes"
        nodes.write_text(
            "Zone,1,Test,City,Op,-Unpublished-,300,CM\n"
            "Host,999,Host,City,Op,-Unpublished-,300,CM\n\n"
            ",1,Public,City,Op,-Unpublished-,300,INA:example.org,ITN:2323,MN\n"
            ",2,Mailer,City,Op,-Unpublished-,300,INA:example.org,ITN,MO\n"
            ",3,Other,City,Op,-Unpublished-,300,INA:other.org,ITN,UMO\n"
            "Hold,4,Hold,City,Op,-Unpublished-,300,INA:held.org,ITN\n")
        result = self.run_js(self.caller, "fido-nodelist-syncterm.js", "nodes", "sync.lst")
        self.assertEqual(result.returncode, 0, result.stdout)
        exported = (ctrl / "sync.lst").read_text()
        self.assertEqual(exported.count("Address="), 1)
        self.assertIn("[Public]", exported)
        self.assertIn("Port=2323", exported)

    def test_coverage(self):
        nodes = self.caller / "ctrl/nodes"
        nodes.write_text(
            "Zone,1,Test,City,Op,-Unpublished-,300,CM,INA:example.org,IBN,XA,MN,PING\n"
            ",2,Test,City,Op,-Unpublished-,300,IMI:sysop@example.org\n"
            ",3,Test,City,Op,1-555-010-0000,9600,V34\n"
            ",4,Test,City,Op,-Unpublished-,300,IBN\n"
            "Hold,5,Test,City,Op,-Unpublished-,300,IBN\n"
            "Pvt,6,Test,City,Op,-Unpublished-,300,IBN\n"
            "Down,7,Test,City,Op,-Unpublished-,300,IBN\n")
        result = self.run_js(self.caller, "fts1coverage.js", str(nodes), "2026-12-24T10:00:00Z")
        self.assertEqual(result.returncode, 0, result.stdout)
        audit = json.loads(result.stdout)
        self.assertEqual(audit["candidates"], 4)
        self.assertEqual(audit["primary"], {"IBN": 1, "IMI": 1, "modem": 1})
        self.assertEqual(audit["gaps"], {"IBN via DNS": 1})
        self.assertEqual(audit["outsideHours"], 2)
        self.assertEqual(audit["mailParents"], {"private": {"unknown": 1}, "hold": {"Zone": 1}})
        self.assertEqual(audit["fileRequests"], {"bark": 1, "barkUpdate": 1, "wazoo": 1, "wazooUpdate": 1})
        self.assertEqual(audit["flags"]["MN"], 1)
        self.assertEqual(audit["flags"]["PING"], 1)

    def test_nodelist_dns_address(self):
        self.nodelist("IBN")
        nodes = self.caller / "ctrl/nodes"
        nodes.write_text(nodes.read_text().replace("\n\n", "\n").replace("INA:127.0.0.1,", ""))
        result = self.run_js(self.caller, "-r", """
            load("fido.js");
            FIDO.FTNDomains.domainDNSMap.fidonet = "example.org";
            writeln(FIDO.parse_addr("1:999/2").inet_host);
        """)
        self.assertEqual(result.stdout.strip(), "f2.n999.z1.example.org")

    def nodelist(self, flags, settings="", phone="-Unpublished-", opt_in=True):
        ctrl = self.caller / "ctrl"
        with (ctrl / "sbbsecho.ini").open("a") as f:
            f.write(f"{settings}\n")
            if opt_in:
                f.write("[BinkP]\nHonorNodeList=true\nFTS1Fallback=true\n")
            f.write("[domain:fidonet]\nZones=1\nNodeList=nodes\n")
        (ctrl / "nodes").write_text(
            "Zone,1,Zone,City,Operator,-Unpublished-,9600,CM\n\n"
            "Host,999,Host,City,Operator,-Unpublished-,9600,CM\n"
            f",2,Test,City,Operator,{phone},9600,CM,INA:127.0.0.1,{flags}\n")

    def exchange(self, protocol="auto", password="00123", success=True, unknown=False,
                 binkit=None, extra_peer="", allow_freq=False):
        ctrl = self.answer / "ctrl"
        config = "[Mailer]\nTimeout=5\n"
        if unknown:
            peer = "AllowUnknown=true\n"
        else:
            peer = f"[node:1:999/1@fidonet]\nPassword=00123\nAllowFreq={str(allow_freq).lower()}\n"
        (ctrl / "fts1.ini").write_text(config + peer + extra_peer)
        ready = ctrl / "ready"
        ready.unlink(missing_ok=True)
        server = subprocess.Popen([JSEXEC, str(ctrl / "accept.js")], **self.runtime(self.answer))
        try:
            for _ in range(200):
                if ready.exists() and ready.stat().st_size:
                    break
                if server.poll() is not None:
                    self.fail(server.communicate()[0])
                time.sleep(.025)
            port = int(ready.read_text())
            if binkit:
                result = binkit(port)
                if result.returncode or "callout success" not in (self.caller / "data/binkstats.ini").read_text():
                    self.fail(result.stdout + (self.caller / "data/binkstats.ini").read_text())
            else:
                (self.caller / "ctrl/fts1.ini").write_text(
                    config + f"[node:1:999/2@fidonet]\nHost=127.0.0.1\nPort={port}\n"
                    f"Password={password}\nProtocol={protocol}\nAllowFreq=false\n")
                result = self.run_js(self.caller, "fts1mailer.js", "-a", "1:999/2")
            output = server.communicate(timeout=15)[0]
        finally:
            if server.poll() is None:
                server.kill()
                server.communicate()
        if success:
            self.assertEqual((result.returncode, server.returncode), (0, 0), result.stdout + output)
            if binkit:
                return (self.caller / "data/binkstats.ini").read_text()
            return json.loads(result.stdout.splitlines()[-1])
        self.assertNotEqual(result.returncode, 0, result.stdout + output)

    def start_gateway(self, script="fts1answer.js", prompt="", timeout=5, enabled=True, answer=2):
        master, slave = os.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)
        bbs = socket.socket()
        self.addCleanup(bbs.close)
        bbs.bind(("127.0.0.1", 0))
        bbs.listen()
        bbs.settimeout(4)
        ctrl = self.answer / "ctrl"
        (ctrl / "fts1.ini").write_text(
            f"[Mailer]\nTimeout=5\nAnswerTimeout={answer}\n[node:1:999/1]\nPassword=00123\nAllowFreq=false\n")
        (ctrl / "sexpots.ini").write_text(
            f"Prompt={prompt}\n[COM]\nDevice={os.ttyname(slave)}\nIgnoreDCD=true\n"
            f"[TCP]\nHost=127.0.0.1\nPort={bbs.getsockname()[1]}\nTelnet=false\n"
            "[Ident]\nEnabled=false\n[MQTT]\nEnabled=false\n")
        if script:
            with (ctrl / "sexpots.ini").open("a") as f:
                f.write(f"[Answer]\nProgram={shutil.which(JSEXEC)}\nScript={script}\nTimeout={timeout}\n")
                if enabled:
                    f.write("Enabled=true\n")
        proc = subprocess.Popen([SEXPOTS, "sexpots.ini", "-live", "-nohangup"], **self.runtime(self.answer))

        def finish():
            if proc.poll() is None:
                proc.kill()
                proc.communicate()
        self.addCleanup(finish)
        return master, bbs, proc

    def serial_until(self, master, expected, proc):
        data = b""
        deadline = time.monotonic() + 5
        while expected not in data and time.monotonic() < deadline:
            if select.select([master], [], [], .1)[0]:
                data += os.read(master, 4096)
            elif proc.poll() is not None:
                self.fail(proc.communicate()[0])
        self.assertIn(expected, data)
        return data

    @unittest.skipUnless(SEXPOTS and hasattr(os, "openpty"), "requires SEXPOTS and a pseudo-terminal")
    def test_sexpots_human(self):
        for script, prompt, typed, enabled in (
                ("fts1answer.js", "", b"Alice\r", True),
                ("fts1answer.js", "Select", b"1Alice\r", True),
                ("fts1answer.js", "", b"Alice\r", False),
                ("", "", b"Alice\r", False)):
            with self.subTest(script=script, prompt=prompt):
                master, bbs, proc = self.start_gateway(script, prompt, enabled=enabled)
                if enabled:
                    self.serial_until(master, b"**EMSI_REQA77E\r", proc)
                else:
                    self.assertNotIn(b"EMSI", self.serial_until(master, b"POTS Support", proc))
                os.write(master, typed)
                with bbs.accept()[0] as peer:
                    peer.settimeout(3)
                    self.assertEqual(peer.recv(6, socket.MSG_WAITALL), b"Alice\r")
                    peer.sendall(b"Welcome\r\n")
                    self.serial_until(master, b"Welcome\r\n", proc)
                output = proc.communicate(timeout=5)[0]
                self.assertEqual(proc.returncode, 0, output)

    @unittest.skipUnless(SEXPOTS and hasattr(os, "openpty"), "requires SEXPOTS and a pseudo-terminal")
    def test_sexpots_silent(self):
        master, bbs, proc = self.start_gateway()
        self.serial_until(master, b"**EMSI_REQA77E\r", proc)
        with bbs.accept()[0] as peer:
            peer.sendall(b"Login: ")
            self.serial_until(master, b"Login: ", proc)
        output = proc.communicate(timeout=5)[0]
        self.assertEqual(proc.returncode, 0, output)

    @unittest.skipUnless(SEXPOTS and hasattr(os, "openpty"), "requires SEXPOTS and a pseudo-terminal")
    def test_sexpots_failed_mail(self):
        master, bbs, proc = self.start_gateway()
        self.serial_until(master, b"**EMSI_REQA77E\r", proc)
        os.write(master, b"\r \r **EM")
        time.sleep(.05)
        os.write(master, b"SI_DAT0000FFFF\r")
        output = proc.communicate(timeout=7)[0]
        self.assertIn("Call accepted", output)
        self.assertIn("Answer script failed", output)
        self.assertFalse(select.select([bbs], [], [], 0)[0])
        self.assertFalse(list((self.answer / "secure").iterdir()))

    @unittest.skipUnless(SEXPOTS and hasattr(os, "openpty"), "requires SEXPOTS and a pseudo-terminal")
    def test_sexpots_script_timeout(self):
        script = self.answer / "ctrl/sleep.js"
        script.write_text("mswait(1500);\n")
        master, bbs, proc = self.start_gateway(script, timeout=1)
        output = proc.communicate(timeout=5)[0]
        self.assertIn("Answer script failed or timed out", output)
        self.assertFalse(select.select([bbs], [], [], 0)[0])

    @unittest.skipUnless(SEXPOTS and hasattr(os, "openpty"), "requires SEXPOTS and a pseudo-terminal")
    def test_sexpots_mail(self):
        for protocol in ("auto", "yoohoo", "fts1"):
            with self.subTest(protocol=protocol):
                master, bbs, proc = self.start_gateway(prompt="Select", answer=4)
                payload = bytes(range(256)) * 4
                (self.caller / "binary.dat").write_bytes(payload)
                (self.caller / "out/03e70002.flo").write_text("^../binary.dat\n")
                (self.caller / "ctrl/fts1.ini").write_text(
                    f"[Mailer]\nTimeout=5\n[node:1:999/2]\nPassword=00123\nProtocol={protocol}\nAllowFreq=false\n")
                self.serial_until(master, b"**EMSI_REQA77E\r", proc)
                # Stand in for the phone line between the calling mailer and SEXPOTS.
                line, caller = socket.socketpair()
                with line, caller:
                    command = """
                        load("fts1/mailer.js");
                        var cfg = new FTS1Config();
                        var stream = new FTS1SocketStream(new Socket(true, Number(argv[0])), {timeout:5});
                        var session = new FTS1Session(stream, cfg, new FTS1BsoBackend(cfg), true);
                        session.serial = true;
                        writeln(JSON.stringify(session.run("1:999/2")));
                    """
                    client = subprocess.Popen([JSEXEC, "-r", command, str(caller.fileno())],
                                              pass_fds=(caller.fileno(),), **self.runtime(self.caller))
                    caller.close()
                    try:
                        deadline = time.monotonic() + 18
                        while time.monotonic() < deadline:
                            readable = select.select([master, line], [], [], .1)[0]
                            if line in readable:
                                data = line.recv(4096)
                                if not data:
                                    break
                                os.write(master, data)
                            if master in readable:
                                line.sendall(os.read(master, 4096))
                            if proc.poll() is not None and not readable:
                                line.shutdown(socket.SHUT_WR)
                                break
                        result = client.communicate(timeout=6)[0]
                    finally:
                        if client.poll() is None:
                            client.kill()
                            client.communicate()
                output = proc.communicate(timeout=8)[0]
                self.assertEqual((client.returncode, proc.returncode), (0, 0), result + output)
                self.assertIn("Call accepted", output)
                self.assertNotIn("Answer script failed", output)
                self.assertEqual(json.loads(result)["mode"], "emsi" if protocol == "auto" else protocol)
                self.assertFalse(select.select([bbs], [], [], 0)[0])
                received = self.answer / "secure/binary.dat"
                self.assertEqual(received.read_bytes(), payload)
                received.unlink()
                self.assertFalse(list((self.caller / "out").iterdir()))

    def test_binkit_refused_then_ifc(self):
        payload = bytes(range(256)) * 8
        (self.caller / "out/03e70002.out").write_bytes(payload)
        (self.answer / "out/03e70001.out").write_bytes(payload[::-1])
        (self.caller / "box").mkdir()
        (self.caller / "box/file.bin").write_bytes(payload)

        def call(port):
            with socket.socket() as refused:
                refused.bind(("127.0.0.1", 0))
                self.nodelist(f"IBN:{refused.getsockname()[1]},IFC:{port}",
                              "SessionPwd=00123\nBinkpAllowPlainAuth=true\nOutbox=../box")
                result = self.run_js(self.caller, "binkit.js")
                self.assertIn("Connection to 127.0.0.1:", result.stdout)
                return result

        stats = self.exchange(binkit=call)
        self.assertIn("info.transport = IFC", stats)
        self.assertIn("successful_callouts = 1", stats)
        self.assertIn("sent_files = 2", stats)
        self.assertIn("received_files = 1", stats)
        self.assertEqual((self.answer / "secure/file.bin").read_bytes(), payload)
        for home, expected in ((self.answer, payload), (self.caller, payload[::-1])):
            packet, = (home / "secure").glob("*.pkt")
            self.assertEqual(packet.read_bytes(), expected)
            self.assertFalse(list((home / "out").iterdir()))
        self.assertFalse(list((self.caller / "box").iterdir()))

    def test_telnet_binary_negotiation(self):
        # An independent peer, including both replies observed on ITN links.
        # Never pass subnegotiation, option bytes or unescaped IAC to FTS.
        client = r"""
            load("fts1/stream.js");
            load("fts1/telnet.js");
            var tcp = new ConnectedSocket("127.0.0.1", Number(argv[0]), {timeout:3});
            try {
                var line = new FTS1Telnet(tcp, 3);
                var received = "";
                while (received.length < 5) {
                    var part = line.recv(5 - received.length, 3);
                    if (!part) throw new Error("Missing Telnet data");
                    received += part;
                }
                line.send(received);
                writeln("binary negotiated");
            } catch (e) { writeln(e.message); }
            finally { tcp.close(); }
        """
        for accept in (True, False):
            with self.subTest(accept=accept), socket.socket() as listener:
                listener.bind(("127.0.0.1", 0))
                listener.listen()
                listener.settimeout(5)
                with subprocess.Popen([JSEXEC, "-r", client, str(listener.getsockname()[1])],
                                      **self.runtime(self.caller)) as proc:
                    with listener.accept()[0] as peer:
                        peer.settimeout(5)
                        self.assertEqual(peer.recv(12, socket.MSG_WAITALL),
                                         bytes.fromhex("fffb00 fffd00 fffb03 fffd03"))
                        if accept:
                            peer.sendall(bytes.fromhex("fffd00 01 fffa18 01ffff ff"))
                            time.sleep(.05)
                            peer.sendall(bytes.fromhex("f0 fffb00 ffff 0d 00 80"))
                            self.assertEqual(peer.recv(6, socket.MSG_WAITALL),
                                             bytes.fromhex("01 ffff 0d 00 80"))
                        else:
                            peer.sendall(bytes.fromhex("fffe00 fffc00 fffe00"))
                            self.assertEqual(peer.recv(1), b"")
                    output = proc.communicate(timeout=6)[0]
                    self.assertIn("binary negotiated" if accept else "refused Telnet binary", output)

    def queued_imi(self):
        script = """
            var mail = new MsgBase("mail");
            if (!mail.open()) throw new Error(mail.last_error);
            for (var n = 1; n <= mail.last_msg; ++n)
                writeln(JSON.stringify([mail.get_msg_header(n), mail.get_msg_body(n, false, false, true)]));
            mail.close();
        """
        result = self.run_js(self.caller, "-r", script)
        self.assertEqual(result.returncode, 0, result.stdout)
        return [json.loads(s) for s in result.stdout.splitlines() if s.startswith("[{")]

    def test_imi_queue(self):
        from email import policy
        from email.parser import Parser

        payload = bytes(range(256)) * 300
        out = self.caller / "out"
        (out / "03e70002.cut").write_bytes(payload)
        (out / "03e70002.hut").write_bytes(b"pickup")
        (out / "03e70002.req").write_bytes(b"request")
        (out / "03e70002.flo").write_text("^../deadbeef.mo0\n")
        bundle = self.caller / "deadbeef.mo0"
        bundle.write_bytes(payload[::-1])
        # IMI is independent of FTS1Fallback. No raw TCP call, even with
        # an advertised IFC endpoint. The session password stays local.
        with socket.socket() as peer:
            peer.bind(("127.0.0.1", 0))
            peer.listen()
            self.nodelist(f"CM,IFC:{peer.getsockname()[1]},IMI:ftn@example.net,IEM:other@example.org",
                          "IMIFallback=true\nSessionPwd=veryprivate\n[BinkP]\nIMIAddress=local@example.org",
                          opt_in=False)
            result = self.run_js(self.caller, "-L6", "binkit.js")
            self.assertFalse(select.select([peer], [], [], 0)[0])
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertFalse(bundle.exists())
        self.assertEqual(sorted(p.suffix for p in out.iterdir()), [".hut", ".req"])
        stats = (self.caller / "data/binkstats.ini").read_text()
        self.assertIn("info.transport = IMI", stats)
        self.assertIn("sent_files = 2", stats)
        messages = self.queued_imi()
        self.assertEqual(len(messages), 2)
        for i, (h, body) in enumerate(messages):
            self.assertEqual((h["subject"], h["to_net_addr"], h["from_net_addr"]),
                             ("FTNbundle", "ftn@example.net", "local@example.org"))
            self.assertEqual(h["to_net_type"], 5)
            self.assertNotIn("veryprivate", str(h) + body)
            headers = [field["data"] for field in h["field_list"] if field["type"] == 176]
            msg = Parser(policy=policy.default).parsestr("\r\n".join(headers) + "\r\n\r\n" + body)
            self.assertEqual(msg.get_content_type(), "multipart/mixed")
            part, = msg.iter_attachments()
            self.assertEqual(part.get_content_type(), "application/octet-stream")
            self.assertEqual(part.get_payload(decode=True), payload if i == 0 else payload[::-1])
            if i == 0:
                self.assertRegex(part.get_filename(), r"^[0-9a-f]{8}\.pkt$")
            else:
                self.assertEqual(part.get_filename(), bundle.name)

    def imi_inbox(self):
        self.nodelist("IMI,IEM:ftn@example.net", "[BinkP]\nIMIAddress=local@example.org", opt_in=False)
        (self.caller / "text").mkdir()
        (self.caller / "text/name.can").write_text("local\n")

    def imi_process(self, message, sender="<ftn@example.net>", recipients=""):
        ctrl = self.caller / "ctrl"
        (ctrl / "message").write_bytes(message)
        (ctrl / "recipients").write_text("[0]\nTo=local@example.org\n" + recipients)
        script = """
            var reverse_path = argv[0], recipient_list_filename = "recipients";
            var message_text_filename = "message", processing_error_filename = "error";
            load("binkit-imi.js", reverse_path);
        """
        error = ctrl / "error"
        error.unlink(missing_ok=True)
        result = self.run_js(self.caller, "-r", script, sender)
        self.assertEqual(result.returncode, 0, result.stdout[:500])
        self.assertFalse(list((self.caller / "secure").iterdir()))
        self.assertFalse(list((self.caller / "in").glob("*.part")))
        return error.read_text().strip() + " " + result.stdout[:400] if error.exists() else ""

    def test_imi_receive(self):
        from email.message import EmailMessage
        from email import policy

        self.imi_inbox()
        payload = bytes(range(256)) * 307 + b"\x00"
        msg = EmailMessage(policy=policy.SMTP)
        msg.set_content("FTN file attached.")
        msg.add_attachment(payload, maintype="application", subtype="octet-stream",
                           filename="deadbeef.mo0")
        msg.set_boundary("=+._(ftn)")
        msg.preamble = "EmailPKT"
        wire = msg.as_bytes()
        self.assertEqual(self.imi_process(wire), "")
        self.assertEqual(self.imi_process(wire.replace(b"\r\n", b"\n")), "")
        for name in ("deadbeef.mo0", "1-deadbeef.mo0"):
            self.assertEqual((self.caller / "in" / name).read_bytes(), payload)
        self.assertTrue((self.caller / "data/fidoin.now").exists())

    @unittest.skipUnless(os.environ.get("SBBS_TEST_EXE"), "requires a local sbbs executable")
    def test_imi_smtp(self):
        import smtplib

        home = self.caller
        ctrl = home / "ctrl"
        # Queue an outbound packet, then act as the receiving node in this
        # private installation. Even the fallback SMTP relay is loopback.
        cfg = ctrl / "sbbsecho.ini"
        original = cfg.read_text()
        self.nodelist("IMI:local@example.org", "IMIFallback=true\n[BinkP]\nIMIAddress=ftn@example.net",
                      opt_in=False)
        payload = bytes(range(256)) * 30
        (home / "out/03e70002.out").write_bytes(payload)
        result = self.run_js(home, "binkit.js", "-l", "1:999/2")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(len(self.queued_imi()), 1)
        cfg.write_text(original)
        self.imi_inbox()
        (home / "data/user").mkdir()
        (ctrl / "mailproc.ini").write_text(
            "[BinkIT-IMI]\nCommand=binkit-imi.js %r\nTo=local@example.org\nPassThru=false\n")
        (ctrl / "domains.cfg").write_text("example.org\n")
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            port = listener.getsockname()[1]
        ini = ctrl / "sbbs.ini"
        ini.write_text(
            f"[Global]\nCtrlDirectory={ctrl}\nTempDirectory={home}/temp\nInterface=127.0.0.1\n"
            "LogLevel=Debug\nSemFileCheckFrequency=1\nBindRetryCount=0\n"
            f"[Mail]\nHostName=example.org\nSMTPPort={port}\nRelayServer=127.0.0.1\n"
            f"RelayPort={port}\nOptions=RELAY_TX|NO_HOST_LOOKUP\n")
        msg = (b'From: ftn@example.net\r\nTo: local@example.org\r\nSubject: FTNbundle\r\n'
               b'Content-Type: multipart/mixed; boundary="test"\r\n\r\n--test\r\n'
               b'Content-Type: application/octet-stream; name="foo.mo0"\r\n'
               b'Content-Transfer-Encoding: base64\r\n\r\nYWJj\r\n--test--\r\n')
        logfile = home / "server.log"
        with logfile.open("wb") as log:
            proc = subprocess.Popen([os.environ["SBBS_TEST_EXE"], "nd", "m!", ini],
                                    stdin=subprocess.PIPE, cwd=home, stdout=log,
                                    stderr=subprocess.STDOUT, env=self.runtime(home)["env"])
            try:
                deadline = time.monotonic() + 10
                while True:
                    try:
                        smtp = smtplib.SMTP("127.0.0.1", port, local_hostname="localhost", timeout=5)
                        break
                    except ConnectionRefusedError:
                        if proc.poll() is not None or time.monotonic() > deadline:
                            raise
                        time.sleep(.1)
                with smtp:
                    smtp.sendmail("ftn@example.net", "local@example.org", msg)
                    with self.assertRaises(smtplib.SMTPDataError) as rejected:
                        smtp.sendmail("other@example.net", "local@example.org", msg)
                    self.assertEqual(rejected.exception.smtp_code, 550)
                self.assertEqual((home / "in/foo.mo0").read_bytes(), b"abc")
                deadline = time.monotonic() + 10
                while not list((home / "in").glob("*.pkt")) and time.monotonic() < deadline:
                    time.sleep(.1)
                packet, = (home / "in").glob("*.pkt")
                self.assertEqual(packet.read_bytes(), payload)
                self.assertFalse(list((home / "secure").iterdir()))
            except Exception:
                print(logfile.read_text(errors="replace")[-1800:])
                raise
            finally:
                proc.terminate()
                try:
                    proc.wait(timeout=8)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                proc.stdin.close()

    def test_imi_rejections(self):
        self.imi_inbox()
        msg = (b'Content-Type: multipart/mixed; boundary="test"\n\n--test\n'
               b'Content-Type: application/octet-stream; name="foo.mo0"\n'
               b'Content-Transfer-Encoding: base64\n\nYWJj\n--test--\n')
        for case, bad in (("path", msg.replace(b"foo", b"../foo")),
                          ("truncated", msg[:-8]), ("encoding", msg.replace(b"YWJj", b"!")),
                          ("extra", msg.replace(b"--test--", b"--test")),
                          ("other-sender", msg), ("multiple", msg), ("unreserved", msg),
                          ("mail-only", msg), ("no-list", msg)):
            with self.subTest(case=case):
                (self.caller / "text/name.can").write_text("" if case == "unreserved" else "local\n")
                if case == "mail-only":
                    with (self.caller / "ctrl/sbbsecho.ini").open("a") as f:
                        f.write("[FidoNet]\nMailOnlyUTC=00:00-12:00,12:00-00:00\n")
                if case == "no-list":
                    (self.caller / "ctrl/nodes").unlink()
                result = self.imi_process(bad,
                    "other@example.net" if case == "other-sender" else "ftn@example.net",
                    "[1]\nTo=other\n" if case == "multiple" else "")
                expected = "451" if case in ("unreserved", "no-list", "mail-only") else "550"
                self.assertEqual(result[:3], expected, result)
                self.assertFalse(list((self.caller / "in").iterdir()))
                self.assertFalse((self.caller / "data/fidoin.now").exists())

    def test_imi_route_order(self):
        (self.caller / "out/03e70002.out").write_bytes(b"queued")
        (self.caller / "ctrl/fts1.ini").write_text("[Modem]\nEnabled=true\nDevice=invalid\n")
        with socket.socket() as refused, socket.socket() as telnet:
            telnet.bind(("127.0.0.1", 0))
            telnet.listen()
            telnet.settimeout(5)
            refused.bind(("127.0.0.1", 0))
            port = refused.getsockname()[1]
            self.nodelist(f"CM,IBN:{port},IFC:{port},ITN:{telnet.getsockname()[1]},IMI,IEM:ftn@example.net",
                          "BinkpTLS=true\nFTS1Modem=true\nIMISubject=FIDO\n[BinkP]\nIMIFallback=true\n"
                          "FTS1Fallback=true\nIMIAddress=local@example.org",
                          phone="1-555-010-0000", opt_in=False)
            with subprocess.Popen([JSEXEC, "-L6", "binkit.js", "-l", "1:999/2"],
                                  **self.runtime(self.caller)) as client:
                with telnet.accept()[0] as peer:
                    peer.settimeout(5)
                    self.assertEqual(peer.recv(12, socket.MSG_WAITALL),
                                     bytes.fromhex("fffb00 fffd00 fffb03 fffd03"))
                    peer.sendall(bytes.fromhex("fffe00 fffc00 fffe00"))
                    self.assertEqual(peer.recv(1), b"")
                output = client.communicate(timeout=6)[0]
                self.assertEqual(client.returncode, 0, output)
        self.assertIn("IFC connection failed", output)
        self.assertIn("ITN connection failed", output)
        self.assertNotIn("via modem", output)
        (header, _), = self.queued_imi()
        self.assertEqual(header["to_net_addr"], "ftn@example.net")
        self.assertEqual(header["subject"], "FIDO")

    def test_imi_binkp_encryption(self):
        # An unreachable BinkP endpoint permits EmailPKT, without ever
        # sending the BinkP session password or trying plaintext BinkP.
        ctrl = self.caller / "ctrl"
        ini = ctrl / "sbbsecho.ini"
        base = ini.read_text()
        packet = self.caller / "out/03e70002.out"
        with socket.socket() as refused:
            refused.bind(("127.0.0.1", 0))
            port = refused.getsockname()[1]
            for count, setting in enumerate(("BinkpTLS=true", "BinkpAllowPlainText=false"), 1):
                with self.subTest(setting=setting):
                    ini.write_text(base)
                    packet.write_bytes(setting.encode())
                    self.nodelist(f"IBN:{port},IMI:ftn@example.net",
                                  f"{setting}\nSessionPwd=private\nIMIFallback=true\n"
                                  "[BinkP]\nIMIAddress=local@example.org", opt_in=False)
                    result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
                    self.assertEqual(result.returncode, 0, result.stdout)
                    self.assertEqual(result.stdout.count(f"Connection to 127.0.0.1:{port} failed"), 1, result.stdout)
                    self.assertFalse(packet.exists(), result.stdout)
                    queued = self.queued_imi()
                    self.assertEqual(len(queued), count)
                    self.assertEqual(queued[-1][0]["to_net_addr"], "ftn@example.net")
                    self.assertNotIn("private", str(queued[-1]))

    def test_binkit_tls_disconnect(self):
        # TCP succeeded. Losing the peer during TLS negotiation must not
        # redirect the packet to email or retry BinkP in plaintext.
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")
        with socket.socket() as primary:
            primary.bind(("127.0.0.1", 0))
            primary.listen()
            primary.settimeout(5)
            self.nodelist(f"IBN:{primary.getsockname()[1]},IMI:ftn@example.net",
                          "BinkpTLS=true\nIMIFallback=true\n[BinkP]\nIMIAddress=local@example.org",
                          opt_in=False)
            with subprocess.Popen([JSEXEC, "binkit.js", "-l", "1:999/2"],
                                  **self.runtime(self.caller)) as client:
                try:
                    with primary.accept()[0] as peer:
                        peer.settimeout(5)
                        self.assertEqual(peer.recv(1), b"\x16")  # TLS handshake
                    output = client.communicate(timeout=5)[0]
                finally:
                    if client.poll() is None:
                        client.kill()
                        client.communicate()
                self.assertEqual(client.returncode, 0, output)
            self.assertFalse(select.select([primary], [], [], 0)[0])
        self.assertEqual(packet.read_bytes(), b"queued")
        self.assertFalse(packet.with_suffix(".bsy").exists())
        self.assertFalse((self.caller / "data/mail.shd").exists())

    def test_imi_opt_in(self):
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")
        ctrl = self.caller / "ctrl"
        ini = ctrl / "sbbsecho.ini"
        base = ini.read_text()
        with socket.socket() as refused:
            refused.bind(("127.0.0.1", 0))
            for case in ("default", "link-disabled", "missing", "other-node", "iem",
                         "hold", "private", "malformed", "queue-error"):
                with self.subTest(case=case):
                    ini.write_text(base)
                    settings = f"BinkpHost=127.0.0.1\nBinkpPort={refused.getsockname()[1]}\n"
                    if case == "link-disabled":
                        settings += "IMIFallback=false\n"
                    settings += "[BinkP]\nIMIAddress=local@example.org\nFTS1Fallback=true"
                    if case != "default":
                        settings += "\nIMIFallback=true"
                    flags = {"iem":"IEM:ftn@example.net", "malformed":"IMI:bad"}.get(case, "IMI:ftn@example.net")
                    self.nodelist("CM," + flags, settings, opt_in=False)
                    nodes = ctrl / "nodes"
                    if case == "missing":
                        nodes.unlink()
                    elif case == "other-node":
                        nodes.write_text(nodes.read_text().replace(",2,Test", ",3,Test"))
                    elif case in ("hold", "private"):
                        prefix = "Hold" if case == "hold" else "Pvt"
                        nodes.write_text(nodes.read_text().replace(",2,Test", prefix + ",2,Test"))
                    if case == "queue-error":
                        (self.caller / "data/mail.shd").mkdir()
                    result = self.run_js(self.caller, "-L6", "binkit.js", "-l", "1:999/2")
                    self.assertEqual(result.returncode, 0, result.stdout)
                    self.assertEqual(packet.read_bytes(), b"queued")
                    self.assertFalse((self.caller / "out/03e70002.bsy").exists())
                    if case == "queue-error":
                        self.assertIn("Cannot open mail queue", result.stdout)
                    else:
                        self.assertFalse((self.caller / "data/mail.shd").exists())

    def test_binkit_telnet(self):
        (self.answer / "ctrl/accept.js").write_text(LISTENER.replace(
            'load("fts1mailer.js");', 'load("fts1/telnet.js");\n'
            'client.socket = new FTS1Telnet(client.socket, 5);\nload("fts1mailer.js");'))
        payload = bytes(range(256)) * 9

        def call(port):
            with socket.socket() as refused:
                refused.bind(("127.0.0.1", 0))
                self.nodelist(f"ITN:{port},IFC:{refused.getsockname()[1]}",
                              "BinkpAllowPlainText=false\nSessionPwd=other")
                (self.caller / "ctrl/fts1.ini").write_text(
                    "[node:1:999/2]\nPassword=00123\nProtocol=fts1\nAllowFreq=false\n")
                result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
                self.assertIn("IFC connection failed", result.stdout)
                return result

        # A classic session starts with an actual FTN packet.
        self.assertEqual(self.run_js(self.caller, "-r", PACKET).returncode, 0)
        (self.caller / "out/03e70002.flo").write_text("^../binary.dat\n")
        (self.caller / "binary.dat").write_bytes(payload)
        stats = self.exchange(binkit=call)
        self.assertIn("info.transport = ITN", stats)
        self.assertIn("info.protocol = fts1/FTS1", stats)
        self.assertEqual((self.answer / "secure/binary.dat").read_bytes(), payload)
        self.assertFalse(list((self.caller / "out").iterdir()))

    @unittest.skipUnless(hasattr(os, "openpty"), "requires a pseudo-terminal")
    def test_binkit_modem(self):
        master, slave = os.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)
        commands = []
        payload = bytes(range(256)) * 4
        (self.caller / "binary.dat").write_bytes(payload)
        (self.caller / "out/03e70002.flo").write_text("^../binary.dat\n")
        (self.caller / "ctrl/fts1.ini").write_text(
            f"[Modem]\nEnabled=true\nDevice={os.ttyname(slave)}\nBaud=57600\n"
            "Init=ATE0V1\nDial=ATDT9,%s\nDialTimeout=5\n[Mailer]\nTimeout=5\n")

        def bridge(port, stop):
            with socket.create_connection(("127.0.0.1", port)) as peer:
                line = b""
                while not stop.is_set():
                    readers = [master] if len(commands) < 2 else [master, peer]
                    readable, _, _ = select.select(readers, [], [], .1)
                    if master in readable:
                        data = os.read(master, 4096)
                        if len(commands) < 2:
                            line += data
                            if line.endswith(b"\r"):
                                commands.append(line)
                                line = b""
                                os.write(master, b"OK\r\n" if len(commands) == 1 else b"CONNECT 33600\r\n")
                        else:
                            peer.sendall(data)
                    if peer in readable:
                        data = peer.recv(4096)
                        if not data:
                            break
                        os.write(master, data)

        def call(port):
            stop = threading.Event()
            thread = threading.Thread(target=bridge, args=(port, stop))
            thread.start()
            try:
                with socket.socket() as refused:
                    refused.bind(("127.0.0.1", 0))
                    self.nodelist(f"IFC:{refused.getsockname()[1]}",
                                  "FTS1Modem=true\nBinkpAllowPlainAuth=true\nSessionPwd=00123",
                                  phone="1-555-010-0000")
                    result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
                    self.assertIn("IFC connection failed", result.stdout)
                    return result
            finally:
                stop.set()
                thread.join(2)

        stats = self.exchange(binkit=call)
        self.assertEqual(commands, [b"ATE0V1\r", b"ATDT9,15550100000\r"])
        self.assertIn("info.transport = modem", stats)
        self.assertIn("info.protocol = emsi/SLK", stats)
        self.assertEqual((self.answer / "secure/binary.dat").read_bytes(), payload)
        self.assertFalse(list((self.caller / "out").iterdir()))
        self.assertFalse((self.caller / "data/fts1-modem.bsy").exists())

    def callout_config(self, wait=0):
        ctrl = self.caller / "ctrl"
        main = ctrl / "main.ini"
        main.write_text("Password=001 Test Pass\n" + main.read_text())
        self.nodelist("CM", "FTS1Modem=true\nBinkpAllowPlainAuth=true\nSessionPwd=00123",
                      phone="1-555-010-0000")
        status, data = socket.socket(), socket.socket()
        for sock in (status, data):
            self.addCleanup(sock.close)
            sock.bind(("127.0.0.1", 0))
            sock.listen()
            sock.settimeout(10)
        (ctrl / "fts1.ini").write_text(
            "[Modem]\nEnabled=true\nTransport=sexpots\nDial=ATX3DT%s\nDialTimeout=5\n"
            f"StatusPort={status.getsockname()[1]}\nDataPort={data.getsockname()[1]}\n"
            f"BusyTimeout={wait}\nRateProvider=fixed\nFixedRatePerMinute=0.01\n"
            "MaxCallSeconds=60\nMaxDailyCost=1.00\n[Mailer]\nTimeout=5\n")
        return status, data

    def callout_client(self, status, data, exercise):
        with subprocess.Popen([JSEXEC, "-L6", "-A", "binkit.js", "-l", "1:999/2"],
                              **self.runtime(self.caller)) as client:
            try:
                with status.accept()[0] as control:
                    control.settimeout(8)
                    self.expect_line(control, b"AUTH 001 Test Pass")
                    exercise(control, data)
                output = client.communicate(timeout=10)[0]
            finally:
                if client.poll() is None:
                    client.kill()
                    client.communicate()
        self.assertNotIn("001 Test Pass", output)
        self.assertNotIn("ab" * 32, output)
        self.assertFalse((self.caller / "data/fts1-modem.bsy").exists())
        self.assertFalse((self.caller / "out/03e70002.bsy").exists())
        return subprocess.CompletedProcess(client.args, client.returncode, output)

    def expect_line(self, sock, expected, end=b"\r\n"):
        buf = bytearray()
        while not buf.endswith(end):
            ch = sock.recv(1)
            self.assertTrue(ch and len(buf) < 128, buf)
            buf.extend(ch)
        self.assertEqual(buf, expected + end)

    def test_sexpots_line_busy(self):
        status, data = self.callout_config()
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")
        stats = self.caller / "data/binkstats.ini"
        for stage in ("status", "handoff", "revoked", "eof", "bad-password"):
            def exercise(control, listener):
                if stage == "status":
                    control.sendall(b"BUSY\r\n")
                elif stage == "bad-password":
                    control.sendall(b"ERROR\r\n")
                else:
                    control.sendall(b"OK " + b"ab" * 32 + b"\r\n")
                    with listener.accept()[0] as channel:
                        channel.settimeout(5)
                        self.expect_line(channel, b"AUTH " + b"ab" * 32)
                        if stage == "eof":
                            channel.shutdown(socket.SHUT_WR)
                        else:
                            channel.sendall(b"BUSY\r\n" if stage == "handoff" else b"ERROR\r\n")
                        self.assertEqual(channel.recv(1), b"")
                    if stage in ("revoked", "eof"):
                        self.expect_line(control, b"STATUS")
                        control.sendall(b"OK STATE=BUSY DCD=0 CTS=0 DSR=0 RI=1\r\n")
                self.assertEqual(control.recv(1), b"")  # Never hang up another caller.
            with self.subTest(stage=stage):
                result = self.callout_client(status, data, exercise)
                self.assertEqual(packet.read_bytes(), b"queued")
                self.assertFalse((self.caller / "data/fts1-tolls.json").exists())
                if stage == "bad-password":
                    self.assertIn("authentication", result.stdout)
                    self.assertIn("failed_callouts = 1", stats.read_text())
                else:
                    self.assertIn("SEXPOTS line busy", result.stdout)
                    self.assertNotIn("failed_callouts", stats.read_text())

    def test_sexpots_remote_busy(self):
        status, data = self.callout_config(wait=5)
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")

        def exercise(control, listener):
            control.sendall(b"OK " + b"ab" * 32 + b"\r\n")
            with listener.accept()[0] as channel:
                channel.settimeout(5)
                self.expect_line(channel, b"AUTH " + b"ab" * 32)
                channel.sendall(b"OK\r\n")
                self.expect_line(channel, b"ATX3DT15550100000", b"\r")
                channel.sendall(b"BUSY\r\n")
                self.expect_line(control, b"HANGUP")
                control.sendall(b"OK\r\n")
                self.assertEqual(channel.recv(1), b"")

        result = self.callout_client(status, data, exercise)
        self.assertIn("Modem reported BUSY", result.stdout)
        self.assertIn("failed_callouts = 1", (self.caller / "data/binkstats.ini").read_text())
        self.assertEqual(packet.read_bytes(), b"queued")

    def test_sexpots_final_ack_before_eof(self):
        # DCD is already low when the first data poll times out. The last
        # SEAlink ACK and EOF have yet to arrive on the independent stream.
        result = self.run_js(self.caller, "-r", r"""
            load("fts1/stream.js");
            load("fts1/sexpots.js");
            var port = Object.create(FTS1Sexpots.prototype);
            port.active = port.online = true;
            port.nextCheck = 0;
            port.status = {poll:function() { return 0; }};
            port.request = function() { return "OK 0"; };
            var polls = 0, input = ["\x06", ""];
            port.data = {
                poll:function() { return polls++ === 0 ? 0 : 1; },
                recv:function() { return input.shift(); }
            };
            if (port.recv(1, 1000) !== "\x06") throw new Error("Missing final ACK");
            try { port.recv(1, 1000); }
            catch (e) {
                if (!port.active && !input.length && e.message === "SEXPOTS carrier lost")
                    exit(0);
                throw e;
            }
            throw new Error("Missing carrier loss at EOF");
        """)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_sexpots_remote_hangup(self):
        status, data = self.callout_config()
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")

        def exercise(control, listener):
            control.sendall(b"OK " + b"ab" * 32 + b"\r\n")
            with listener.accept()[0] as channel:
                channel.settimeout(5)
                self.expect_line(channel, b"AUTH " + b"ab" * 32)
                channel.sendall(b"OK\r\n")
                self.expect_line(channel, b"ATX3DT15550100000", b"\r")
                channel.sendall(b"CONNECT 33600\r\n")
                self.expect_line(control, b"DCD")
                control.sendall(b"OK 1\r\n")
                channel.shutdown(socket.SHUT_WR)
                # The server already released the line. No DRAIN or HANGUP.
                self.assertEqual(control.recv(1), b"")

        result = self.callout_client(status, data, exercise)
        self.assertIn("SEXPOTS carrier lost", result.stdout)
        self.assertIn("failed_callouts = 1", (self.caller / "data/binkstats.ini").read_text())
        self.assertEqual(packet.read_bytes(), b"queued")

    def test_sexpots_binkit_callout(self):
        status, data = self.callout_config(wait=5)
        payload = bytes(range(256)) * 4 + b"\r\nNO CARRIER\r\n"
        (self.caller / "binary.dat").write_bytes(payload)
        (self.caller / "out/03e70002.flo").write_text("^../binary.dat\n")

        def call(port):
            def exercise(control, listener):
                control.sendall(b"BUSY\r\n")
                self.expect_line(control, b"ACQUIRE")
                control.sendall(b"OK " + b"ab" * 32 + b"\r")
                control.sendall(b"\n")
                with listener.accept()[0] as channel, socket.create_connection(("127.0.0.1", port)) as peer:
                    channel.settimeout(8)
                    self.expect_line(channel, b"AUTH " + b"ab" * 32)
                    channel.sendall(b"OK\r\n")
                    self.expect_line(channel, b"ATX3DT15550100000", b"\r")
                    channel.sendall(b"\r\nCONNECT 33600\r\n")
                    self.expect_line(control, b"DCD")
                    control.sendall(b"OK 1\r\n")
                    readers = [control, channel, peer]
                    while True:
                        ready = select.select(readers, [], [], 10)[0]
                        self.assertTrue(ready)
                        if control in ready:
                            if control.recv(3, socket.MSG_PEEK | socket.MSG_WAITALL) == b"DRA":
                                self.expect_line(control, b"DRAIN")
                                self.assertEqual(channel.recv(1), b"")
                                control.sendall(b"OK\r\n")
                                return
                            self.expect_line(control, b"DCD")
                            control.sendall(b"OK 1\r\n")
                        for src, dst in ((peer, channel), (channel, peer)):
                            if src in ready:
                                block = src.recv(4096)
                                if not block:
                                    readers.remove(src)
                                else:
                                    dst.sendall(block)
            return self.callout_client(status, data, exercise)

        stats = self.exchange(binkit=call)
        self.assertIn("info.protocol = emsi/SLK", stats)
        self.assertEqual((self.answer / "secure/binary.dat").read_bytes(), payload)
        self.assertFalse(list((self.caller / "out").iterdir()))
        self.assertEqual(json.loads((self.caller / "data/fts1-tolls.json").read_text())["millionths"], 10000)

    @unittest.skipUnless(SEXPOTS and os.environ.get("SEXPOTS_SIP"), "requires SEXPOTS with D-Modem")
    def test_sexpots_sip_callout(self):
        # Two real modems on loopback. No registrar, public PSTN or BBS.
        status, data = self.callout_config()
        sp, dp = status.getsockname()[1], data.getsockname()[1]
        status.close()
        data.close()
        with socket.socket(type=socket.SOCK_DGRAM) as src, socket.socket(type=socket.SOCK_DGRAM) as dst:
            for sock in (src, dst):
                sock.bind(("127.0.0.1", 0))
            caller_port, answer_port = src.getsockname()[1], dst.getsockname()[1]
        fts = self.caller / "ctrl/fts1.ini"
        fts.write_text(fts.read_text().replace("ATX3DT%s", f"ATX3DTsip:%s@127.0.0.1:{answer_port}")
                       .replace("DialTimeout=5", "DialTimeout=90").replace("MaxCallSeconds=60", "MaxCallSeconds=120")
                       .replace("Timeout=5", "Timeout=20"))
        (self.answer / "ctrl/fts1.ini").write_text(
            "[Mailer]\nTimeout=20\nAnswerTimeout=10\n[node:1:999/1]\nPassword=00123\nAllowFreq=false\n")
        payload = bytes(range(256)) * 2 + b"NO CARRIER\r\n"
        (self.caller / "binary.dat").write_bytes(payload)
        (self.caller / "out/03e70002.flo").write_text("^../binary.dat\n")

        def start(home, port, extra):
            ini = home / "ctrl/sexpots.ini"
            ini.write_text(extra + f"[SIP]\nEnabled=true\nPort={port}\nAcceptFrom=127.0.0.1\n"
                           "[TCP]\nHost=127.0.0.1\nPort=9\nTelnet=false\n[Ident]\nEnabled=false\n[MQTT]\nEnabled=false\n")
            runtime = self.runtime(home)
            runtime["env"]["SIP_LISTEN_ADDR"] = "127.0.0.1"
            proc = subprocess.Popen([shutil.copy(SEXPOTS, home / "sexpots"), ini], **runtime)

            def stop():
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        return proc.communicate(timeout=10)[0]
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.communicate()
                        raise
            self.addCleanup(stop)
            return stop

        def wait_ready():
            end = time.monotonic() + 15
            while time.monotonic() < end:
                try:
                    with socket.create_connection(("127.0.0.1", sp), timeout=3) as control:
                        control.sendall(b"AUTH 001 Test Pass\r\n")
                        with control.makefile("rb") as replies:
                            if replies.readline(128).startswith(b"OK "):
                                control.sendall(b"QUIT\r\n")
                                self.assertEqual(replies.readline(128), b"OK\r\n")
                                return
                except ConnectionRefusedError:
                    pass
                time.sleep(.1)
            self.fail("SEXPOTS did not release its line")

        answer = start(self.answer, answer_port, "[Answer]\nEnabled=true\n"
                       f"Program={shutil.which(JSEXEC)}\nScript=fts1answer.js\nTimeout=120\n")
        caller = start(self.caller, caller_port, f"[Callout]\nEnabled=true\nStatusPort={sp}\nDataPort={dp}\n")
        wait_ready()
        result = subprocess.run([JSEXEC, "-A", "-L6", "binkit.js", "-l", "1:999/2"],
                                timeout=145, **self.runtime(self.caller))
        self.assertIn("successful_callouts = 1", (self.caller / "data/binkstats.ini").read_text(), result.stdout)
        wait_ready()
        caller()
        output = answer()
        self.assertIn("Call accepted by fts1answer.js", output)
        self.assertNotIn("Answer script failed", output)
        self.assertEqual((self.answer / "secure/binary.dat").read_bytes(), payload)
        self.assertFalse(list((self.caller / "out").iterdir()))

    def test_binkit_denied_country(self):
        self.nodelist("CM", "FTS1Modem=true\nBinkpAllowPlainAuth=true\nSessionPwd=00123",
                      phone="44-20-7123-4567")
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")
        (self.caller / "ctrl/fts1.ini").write_text(
            "[Modem]\nEnabled=true\nDevice=absent\nAllowCountryCodes=1, 44\n"
            "DenyCountryCodes=+44\nRateProvider=voipms\n")
        result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
        self.assertIn("blocks country code +44", result.stdout)
        self.assertEqual(packet.read_bytes(), b"queued")
        self.assertFalse(packet.with_suffix(".bsy").exists())
        self.assertFalse((self.caller / "data/fts1-modem.bsy").exists())

    def test_high_cost_destinations(self):
        # Exercise the shipped lines through the real INI reader, including
        # entries near the end of each long value.
        shutil.copyfile(ROOT / "ctrl/fts1.ini.example", self.caller / "ctrl/fts1.ini")
        result = self.run_js(self.caller, "-r", r"""
            load("fts1/config.js");
            load("fts1/stream.js");
            load("fts1/modem.js");
            var options = new FTS1Config(undefined, {echo:{is_flo:true},
                addresses:["1:999/1"]}).modem;
            function blocked(number, reason) {
                try { new FTS1Tolls(options, number); }
                catch(e) { if (String(e).indexOf(reason) >= 0) return; throw e; }
                throw new Error("Unexpectedly permitted " + number);
            }
            var countries = fts1SplitList(options.denycountrycodes);
            var prefixes = fts1SplitList(options.denynumberprefixes);
            if (countries.length !== 123 || prefixes.length !== 50)
                throw new Error("Incomplete high-cost snapshot");
            countries.forEach(function(c) { blocked(c + "123456789", "country code +" + c); });
            prefixes.forEach(function(p) { blocked(p + "1234567", "blocks prefix +" + p); });
            ["74951234567", "77271234567", "61234567890", "998123456789",
             "21112345678", "38312345678"].forEach(function(n) { blocked(n, "country code"); });
            ["1264", "1658", "1664", "1758", "1876", "26226201", "2622629", "262693",
             "26226874", "2629763", "2902", "2905", "6723"].forEach(function(p) {
                blocked(p + "1234567", "blocks prefix +" + p);
            });
            ["12125550100", "16135550100", "442071234567", "262269123456",
             "262639123456", "262262001234", "262268751234", "2908123", "6721123456"]
                .forEach(function(n) { new FTS1Tolls(options, n); });
            options = {allowcountrycodes:"1", denynumberprefixes:"+1876", rateprovider:"voipms"};
            blocked("18765550100", "blocks prefix +1876");
            options.denynumberprefixes = "1";
            blocked("12125550100", "Invalid DenyNumberPrefixes");
            options.denynumberprefixes = "1876*";
            blocked("12125550100", "Invalid DenyNumberPrefixes");
        """)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_modem_country_codes(self):
        result = self.run_js(self.caller, "-r", r"""
            load("fts1/config.js");
            load("fts1/stream.js");
            load("fts1/modem.js");
            var options = {allowcountrycodes:"+1, 44 358", denycountrycodes:"+44"};
            function blocked(number, reason) {
                try { new FTS1Tolls(options, number); }
                catch(e) { if (String(e).indexOf(reason) >= 0) return; throw e; }
                throw new Error("Unexpectedly permitted " + number);
            }
            new FTS1Tolls(options, "15550100000");
            new FTS1Tolls(options, "35891234567");
            blocked("442071234567", "blocks country code +44"); // Deny wins.
            blocked("35311234567", "blocks country code +353");
            options.allowcountrycodes = "";
            new FTS1Tolls(options, "35311234567");
            blocked("442071234567", "blocks country code +44");
            options.denycountrycodes = "870, 881";
            blocked("881612345678", "blocks country code +881");
            options.denycountrycodes = "011";
            blocked("15550100000", "Invalid DenyCountryCodes");
            options.denycountrycodes = "";
            ["4", "+35", "141", "1234", "US", "*", ","].forEach(function(code) {
                options.allowcountrycodes = code;
                blocked("15550100000", "Invalid AllowCountryCodes");
            });
            // No account configured. Policy must reject before requesting a quote.
            options.allowcountrycodes = "1";
            options.rateprovider = "voipms";
            blocked("442071234567", "blocks country code +44");
        """)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertFalse((self.caller / "data/fts1-tolls.json").exists())

    def test_voipms_modem_rates(self):
        (self.caller / "ctrl/fts1.ini").write_text(
            "[Modem]\nRateProvider=voipms\nMaxRatePerMinute=0.025\nMaxDailyCost=0.25\n"
            "MaxCallSeconds=600\n[VoIPms]\nUsername=test@example.com\nPassword=00123&%\nRoute=2\n")
        result = self.run_js(self.caller, "-r", r"""
            load("fts1/config.js");
            load("fts1/stream.js");
            load("fts1/modem.js");
            var options = new FTS1Config(undefined, {echo:{is_flo:true},
                addresses:["1:999/1"]}).modem;
            var quote = {prefix:"1555", increment:"6", rate:"0.025"};
            var reply = {status:"success", route:[{value:2}],
                rates:[{prefix:1, increment:60, rate:"0.15"}, quote]};
            var sent, oldSocket = false, writeError = false;
            function ConnectedSocket(host, port) {
                if (host !== "voip.ms" || port != 443) throw new Error("Bad endpoint");
                if (!oldSocket) this.tls_trust = undefined;
                var headers = ["HTTP/1.0 200 OK", ""], body = JSON.stringify(reply);
                this.close = this.poll = function() {};
                this.send = function(s) {
                    if (!this.ssl_session || this.tls_trust !== "system") throw new Error("TLS");
                    if (writeError) return false;
                    sent += s;
                    return s.length;
                };
                this.recvline = function() { return headers.shift(); };
                this.recv = function() { var value = body; body = ""; return value; };
            }
            function lookup() {
                sent = "";
                return new FTS1Tolls(options, "15550100000");
            }
            function reject(reason) {
                try { lookup(); }
                catch(e) {
                    if (String(e).indexOf(reason) >= 0 && String(e).indexOf("00123") < 0) return;
                    throw new Error("Incorrect error");
                }
                throw new Error("Expected " + reason);
            }
            var t = lookup();
            if (t.cost(7) !== 5000 || t.cost(600) !== 250000 ||
                sent.indexOf("method=getTerminationRates&api_username=test%40example.com" +
                    "&api_password=00123%26%25&query=15550100000&route=2 ") < 0)
                throw new Error("Bad rate or request");
            oldSocket = true;
            reject("request failed");
            if (sent.length) throw new Error("Sent credentials without verified HTTPS");
            oldSocket = false;
            writeError = true;
            reject("request failed");
            writeError = false;
            reply.route[0].value = 1;
            reject("configured route");
            reply.route[0].value = 2;
            quote.rate = "0.025001";
            reject("MaxRatePerMinute");
            quote.rate = "0.025";
            reply.rates.push({prefix:1555, increment:60, rate:"0.02"});
            reject("Conflicting");
            reply.rates = [];
            reject("No matching");
        """)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertNotIn("00123", result.stdout)

    def test_modem_daily_budget(self):
        script = r"""
            load("fts1/config.js");
            load("fts1/stream.js");
            load("fts1/modem.js");
            var options = {device:"mock", rateprovider:"fixed", fixedrateperminute:"0.025",
                billingincrement:6, maxdailycost:"0.05", maxcallseconds:61};
            var tolls = new FTS1Tolls(options);
            if (tolls.cost(6) !== 2500 || tolls.cost(6.01) !== 5000 ||
                tolls.cost(61) !== 27500) throw new Error("Bad rounding");
            var now = time();
            if (argv[0] === "reserve") {
                tolls.reserve(now);
                exit(0); // Simulate an interrupted call.
            }
            var port = {
                dialed:false,
                open:function() { this.is_open = true; return true; },
                close:function() { this.is_open = false; },
                send:function(cmd) {
                    this.dialed = /^ATD/.test(cmd);
                    this.response = this.dialed ? "CONNECT\r" : "OK\r";
                    return true;
                },
                recv:function() {
                    var next = this.response[0];
                    this.response = this.response.slice(1);
                    return next;
                }
            };
            function fails(fn, reason) {
                try { fn(); }
                catch(e) { if (String(e).indexOf(reason) >= 0) return; throw e; }
                throw new Error("Expected " + reason);
            }
            function dial() {
                return new FTS1Modem(options, "15550100000", function(){return true;}, port);
            }
            fails(dial, argv[0] === "broken" ? "Invalid modem toll" : "MaxDailyCost");
            if (port.dialed || port.is_open || file_exists(system.data_dir + "fts1-modem.bsy"))
                throw new Error("Blocked modem dial or lock leak");
            if (argv[0] === "broken") exit(0);
            options.maxdailycost = "0.055"; // Exact fit after interrupted reservation.
            var call = dial();
            if (!port.dialed) throw new Error("No dial");
            call.started -= 62;
            fails(function() { call.recv(1, 30); }, "MaxCallSeconds");
            fails(function() { call.send("x"); }, "MaxCallSeconds");
            if (port.dtr) throw new Error("Deadline did not drop DTR");
            call.close();
            tolls.reserve(now + 86400);
            tolls.settle(1);
            fails(function() { tolls.reserve(now); }, "rollback");
            options.maxrateperminute = "0.024999";
            fails(dial, "MaxRatePerMinute");
        """
        ledger = self.caller / "data/fts1-tolls.json"
        for phase, amount in (("reserve", 27500), ("retry", 2500)):
            result = self.run_js(self.caller, "-r", script, phase)
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertEqual(json.loads(ledger.read_text())["millionths"], amount)

        ledger.write_text("{}")
        result = self.run_js(self.caller, "-r", script, "broken")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(ledger.read_text(), "{}")

    def test_modem_busy_and_closed_window(self):
        result = self.run_js(self.caller, "-r", r"""
            load("fts1/config.js");
            load("fts1/stream.js");
            load("fts1/modem.js");
            var port = {
                open:function() { this.is_open = true; this.sent = []; return true; },
                close:function() { this.is_open = false; },
                send:function(cmd) {
                    this.sent.push(cmd);
                    this.response = /^ATD/.test(cmd) ? "BUSY\r" : "OK\r";
                    return true;
                },
                recv:function() {
                    var next = this.response[0];
                    this.response = this.response.slice(1);
                    return next;
                }
            };
            [false, true].forEach(function(open) {
                var reason = "";
                try {
                    new FTS1Modem({device:"mock", hangup:"ATH0"}, "15550100000",
                        function() { return open; }, port);
                } catch (error) { reason = error.message; }
                var expected = open ? "ATZ\rATDT15550100000\rATH0\r" : "ATZ\rATH0\r";
                if (reason.indexOf(open ? "BUSY" : "window closed") === -1 ||
                    port.is_open || port.sent.join("") !== expected ||
                    file_exists(system.data_dir + "fts1-modem.bsy"))
                    throw new Error("Unexpected modem state " + reason);
            });
        """)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_binkit_public(self):
        payload = b"nonsecure"
        (self.caller / "out/03e70002.out").write_bytes(payload)

        def call(port):
            self.nodelist(f"IFC:{port}")
            return self.run_js(self.caller, "binkit.js", "-l", "1:999/2")

        self.exchange(unknown=True, binkit=call)
        received, = (self.answer / "in").glob("*.pkt")
        self.assertEqual(received.read_bytes(), payload)
        self.assertFalse(list((self.answer / "secure").iterdir()))
        self.assertFalse(list((self.caller / "out").iterdir()))

    def test_binkit_rejected(self):
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")
        with socket.socket() as primary, socket.socket() as trap:
            for listener in (primary, trap):
                listener.bind(("127.0.0.1", 0))
                listener.listen()
            primary.settimeout(5)
            trap.settimeout(.1)
            with socket.socket() as refused:
                refused.bind(("127.0.0.1", 0))
                failed = refused.getsockname()[1]
            self.nodelist(f"IBN:{failed},IBN:{primary.getsockname()[1]},IBN:{trap.getsockname()[1]},"
                          f"IFC:{trap.getsockname()[1]},IMI:ftn@example.net",
                          "SessionPwd=private\nBinkpAllowPlainAuth=true\nFTS1Fallback=true\nIMIFallback=true\n"
                          "[BinkP]\nIMIAddress=local@example.org", opt_in=False)
            with subprocess.Popen([JSEXEC, "binkit.js", "-l", "1:999/2"],
                                  **self.runtime(self.caller)) as client:
                try:
                    with primary.accept()[0] as peer:
                        peer.settimeout(5)
                        self.assertTrue(peer.recv(4096))
                        error = b"\x07Password mismatch"
                        peer.sendall(struct.pack(">H", 0x8000 | len(error)) + error)
                        client.communicate(timeout=5)
                finally:
                    if client.poll() is None:
                        client.kill()
                self.assertEqual(client.returncode, 0)
            with self.assertRaises(socket.timeout):
                trap.accept()
        self.assertEqual(packet.read_bytes(), b"queued")
        self.assertFalse(packet.with_suffix(".bsy").exists())
        self.assertIn("failed_callouts = 1", (self.caller / "data/binkstats.ini").read_text())
        self.assertFalse((self.caller / "data/mail.shd").exists())

    @unittest.skipUnless(os.environ.get("BINKD"), "requires a local binkd executable")
    def test_binkd_nr(self):
        # Use inetd mode so the reference mailer only sees a private loopback
        # socket. Transfer in both directions and require NR on the wire.
        answer = self.answer
        cfg = answer / "ctrl/binkd.conf"
        (answer / "partial").mkdir()
        cfg.write_text(
            f"domain fidonet {answer}/out 1\naddress 1:999/2@fidonet\n"
            "sysname Reference\nsysop Operator\nlocation Loopback\nnodeinfo 115200,TCP,BINKP\n"
            f"inbound {answer}/secure\ninbound-nonsecure {answer}/in\n"
            f"temp-inbound {answer}/partial\nlog {answer}/data/binkd.log\n"
            "loglevel 10\nconlog 5\nnode 1:999/1@fidonet -nr - shared\n")
        payload = bytes(range(256)) * 300
        for home, dest, name, data in ((self.caller, 2, "forward.bin", payload),
                                      (answer, 1, "reverse.bin", payload[::-1])):
            path = home / name
            path.write_bytes(data)
            (home / f"out/03e7000{dest}.flo").write_text(f"^{path}\n")
        with socket.socket() as server:
            server.bind(("127.0.0.1", 0))
            server.listen()
            server.settimeout(6)
            self.nodelist(f"IBN:{server.getsockname()[1]}", "SessionPwd=shared")
            config = self.caller / "ctrl/sbbsecho.ini"
            config.write_text(config.read_text().replace("[BinkP]", "[BinkP]\nPLZ=true\nCRC=true"))
            with subprocess.Popen([JSEXEC, "binkit.js", "-l", "1:999/2"],
                                  **self.runtime(self.caller)) as client:
                try:
                    with server.accept()[0] as conn:
                        ref = subprocess.run([os.environ["BINKD"], "-i", str(cfg)],
                                             cwd=cfg.parent, stdin=conn, stdout=conn,
                                             stderr=subprocess.PIPE, timeout=12)
                    output = client.communicate(timeout=8)[0]
                finally:
                    if client.poll() is None:
                        client.kill()
                        client.communicate()
        self.assertEqual(ref.returncode, 0, (ref.stderr, output))
        log = (answer / "data/binkd.log").read_text(errors="replace")
        self.assertEqual(client.returncode, 0, output)
        self.assertEqual((answer / "secure/forward.bin").read_bytes(), payload)
        self.assertEqual((self.caller / "secure/reverse.bin").read_bytes(), payload[::-1])
        self.assertIn("NR mode", log)
        self.assertIn("OPT PLZ CRC", log)
        self.assertFalse((self.caller / "forward.bin").exists())
        self.assertFalse((answer / "reverse.bin").exists())

    @unittest.skipUnless(os.environ.get("BINKD"), "requires a local binkd executable")
    def test_binkd_caller(self):
        """Let the reference implementation negotiate NR as the caller."""
        home = self.caller
        ctrl = self.answer / "ctrl"
        (ctrl / "accept.js").write_text(LISTENER.replace("fts1mailer.js", "binkit.js"))
        with (ctrl / "sbbsecho.ini").open("a") as config:
            config.write("SessionPwd=shared\n[BinkP]\nCRC=true\nPLZ=true\n")
        (home / "partial").mkdir()
        payload = bytes(range(256)) * 200
        for folder, node, name, data in ((home, 2, "forward.bin", payload),
                                         (self.answer, 1, "reverse.bin", payload[::-1])):
            file = folder / name
            file.write_bytes(data)
            (folder / f"out/03e7000{node}.flo").write_text(f"^{file}\n")
        server = subprocess.Popen([JSEXEC, str(ctrl / "accept.js")], **self.runtime(self.answer))
        try:
            ready = ctrl / "ready"
            for _ in range(200):
                if ready.exists() and ready.stat().st_size:
                    break
                if server.poll() is not None:
                    self.fail(server.communicate()[0])
                time.sleep(.025)
            port = int(ready.read_text())
            cfg = home / "ctrl/binkd.conf"
            cfg.write_text(
                f"domain fidonet {home}/out 1\naddress 1:999/1@fidonet\n"
                "sysname Reference\nsysop Operator\nlocation Loopback\nnodeinfo 115200,TCP,BINKP\n"
                f"inbound {home}/secure\ninbound-nonsecure {home}/in\n"
                f"temp-inbound {home}/partial\nlog {home}/data/binkd.log\n"
                f"loglevel 10\nconlog 5\nnode 1:999/2@fidonet -nr 127.0.0.1:{port} shared\n")
            result = subprocess.run([os.environ["BINKD"], "-p", str(cfg)], timeout=15,
                                    cwd=cfg.parent, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            self.assertEqual(result.returncode, 0, result.stdout)
            log = (home / "data/binkd.log").read_text(errors="replace")
            self.assertIn("NR mode", log)
            output = server.communicate(timeout=6)[0]
            self.assertEqual(server.returncode, 0, output)
            self.assertEqual((self.answer / "secure/forward.bin").read_bytes(), payload)
            self.assertEqual((home / "secure/reverse.bin").read_bytes(), payload[::-1])
        finally:
            if server.poll() is None:
                server.kill()
                server.communicate()

    def test_binkp_extensions(self):
        self.binkp_extensions(False)

    def test_binkp_nz(self):
        self.binkp_extensions(True)

    def binkp_extensions(self, disable):
        import zlib
        payload = (bytes(range(256)) + b"Correct PLZ frames") * 57
        (self.caller / "out/send.bin").write_bytes(payload)
        script = """
            load("binkp.js");
            var bp = new BinkP("ExtensionTest/1", "../in");
            bp.sock = new ConnectedSocket("127.0.0.1", Number(argv[0]), {timeout:5});
            bp.timeout = 5;
            bp.plz = bp.crc = true;
            bp.offerExtensions();
            bp.recvFrame(5);
            bp.addFile("../out/send.bin");
            if (!bp.session() || bp.received_files.length !== 1 || bp.failed_received_files.length !== 1)
                throw new Error("Unexpected CRC results");
        """
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen()
            listener.settimeout(6)
            client = subprocess.Popen([JSEXEC, "-r", script, str(listener.getsockname()[1])],
                                      **self.runtime(self.caller))
            try:
                with listener.accept()[0] as peer, peer.makefile("rb") as reader:
                    peer.settimeout(6)

                    def get():
                        size, = struct.unpack(">H", reader.read(2))
                        return size >> 14, reader.read(size & 0x3fff)

                    def send(data, mode=2):
                        peer.sendall(struct.pack(">H", (mode << 14) | len(data)) + data)

                    self.assertEqual(get(), (2, b"\0OPT PLZ CRC"))
                    send(b"\0OPT PLZ CRC")
                    mode, offer = get()
                    self.assertEqual(mode, 2)
                    self.assertEqual(offer.split()[0], b"\x03send.bin")
                    self.assertEqual(int(offer.split()[4], 16), zlib.crc32(payload))
                    mode, data = get()
                    self.assertEqual(mode, 1)
                    self.assertEqual(zlib.decompress(data), payload)
                    if disable:
                        self.assertEqual(get(), (2, b"\x05"))
                        send(b"\x09" + b" ".join(offer[1:].split()[:3]) + b" 100 NZ")
                        self.assertEqual(get(), (2, offer.replace(b" 0 ", b" 100 ")))
                        self.assertEqual(get(), (0, payload[100:]))
                    send(b"\x06" + b" ".join(offer[1:].split()[:3]))
                    self.assertEqual(get(), (2, b"\x05"))
                    for name, crc, reply in (("bad", 0, b"\x0a"), ("ok", zlib.crc32(payload), b"\x06")):
                        fields = f"{name}.bin {len(payload)} 1700000000".encode()
                        send(b"\x03" + fields + f" 0 {crc:x}".encode())
                        if disable:
                            send(payload, 0)
                        else:
                            send(zlib.compress(payload), 1)
                        self.assertEqual(get(), (2, reply + fields))
                    send(b"\x05")
                output = client.communicate(timeout=6)[0]
                self.assertEqual(client.returncode, 0, output)
            finally:
                if client.poll() is None:
                    client.kill()
                    client.communicate()
        self.assertEqual((self.caller / "in/ok.bin").read_bytes(), payload)
        self.assertFalse((self.caller / "in/bad.bin").exists())

    def test_binkp_nr(self):
        # Exercise the frames with an independent peer, including an OPT after
        # authentication. A custom receiver explicitly opts into partial files.
        script = """
            load("binkp.js");
            var bp = new BinkP("NRTest/1", "../in");
            bp.sock = new ConnectedSocket("127.0.0.1", Number(argv[0]), {timeout:5});
            bp.timeout = 5;
            bp.want_callback = function() { return this.file.ACCEPT; };
            bp.sendCmd(bp.command.M_NUL, "OPT CRYPT");
            if (bp.sent_nr) throw new Error("Unrelated option enabled NR");
            bp.recvFrame(5);
            if (!bp.nonreliable || bp.sent_nr) throw new Error("Invalid NR handshake state");
            bp.addFile("../out/a.bin");
            bp.addFile("../out/b.bin");
            bp.addFile("../out/c.bin");
            if (!bp.session() || bp.sent_files.length !== 2 || bp.failed_sent_files.length !== 1)
                throw new Error("Incorrect NR transfer results");
        """
        for name in ("a.bin", "b.bin", "c.bin"):
            (self.caller / "out" / name).write_bytes(b"abcdef")
        partial = self.caller / "in/resume.bin"
        partial.write_bytes(b"abc")
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen()
            listener.settimeout(5)
            port = str(listener.getsockname()[1])
            with subprocess.Popen([JSEXEC, "-r", script, port], **self.runtime(self.caller)) as client:
                try:
                    with listener.accept()[0] as peer, peer.makefile("rb") as reader:
                        peer.settimeout(5)

                        def send(cmd, value=b""):
                            if cmd is None:
                                peer.sendall(struct.pack(">H", len(value)) + value)
                            else:
                                peer.sendall(struct.pack(">H", 0x8001 + len(value)) + bytes([cmd]) + value)

                        def receive(cmd):
                            header = reader.read(2)
                            self.assertEqual(len(header), 2, "BinkP disconnected")
                            size, = struct.unpack(">H", header)
                            data = reader.read(size & 0x7fff)
                            self.assertEqual(bool(size & 0x8000), cmd is not None)
                            if cmd is None:
                                return data
                            self.assertEqual(data[0], cmd, data)
                            return data[1:]

                        self.assertEqual(receive(0), b"OPT CRYPT")
                        send(0, b"OPT NR")
                        self.assertEqual(receive(0), b"OPT NR")
                        send(0, b"OPT NR")  # No second echo.
                        offer = receive(3)
                        self.assertTrue(offer.startswith(b"a.bin 6 ") and offer.endswith(b" -1"), offer)
                        request = offer.rsplit(b" ", 1)[0] + b" 3"
                        send(9, request)
                        self.assertEqual(receive(3), request)
                        self.assertEqual(receive(None), b"def")
                        send(6, offer.rsplit(b" ", 1)[0])
                        # A peer can already have the offered file or defer it.
                        for name, cmd in ((b"b.bin", 6), (b"c.bin", 10)):
                            offer = receive(3)
                            self.assertEqual(offer.split()[0], name)
                            self.assertTrue(offer.endswith(b" -1"))
                            send(cmd, offer.rsplit(b" ", 1)[0])
                        self.assertEqual(receive(5), b"")
                        send(3, b"resume.bin 6 1700000000 -1")
                        self.assertEqual(receive(9), b"resume.bin 6 1700000000 3")
                        send(3, b"resume.bin 6 1700000000 3")
                        send(None, b"def")
                        self.assertEqual(receive(6), b"resume.bin 6 1700000000")
                        send(5)
                    output = client.communicate(timeout=6)[0]
                    self.assertEqual(client.returncode, 0, output)
                finally:
                    if client.poll() is None:
                        client.kill()
                        client.communicate()
        self.assertEqual(partial.read_bytes(), b"abcdef")

    def test_sealink_restart(self):
        script = """
            load("fts1/mailer.js");
            var backend = new FTS1BsoBackend({mailer:{stateDir:system.data_dir}});
            var link = new FTS1SeaLink();
            var header = link.packet(0, link.header({name:"TEST.ZIP", size:200,
                timestamp:1700000000}), true, true);
            var first = link.packet(1, [1,2,3], true, false);
            var second = link.packet(2, [4,5,6], true, false);
            var options = {};
            var done = backend.seaRecovery("1:999/2", options);
            var partial = new FTS1MemoryStream(header.concat(first));
            var failed = false;
            try { link.receive(partial, options); }
            catch (e) { failed = true; }
            finally { done(false); }
            if (!failed || directory(system.data_dir+"sealink/*.part").length !== 1)
                throw new Error("Incomplete transfer not saved");
            options = {};
            done = backend.seaRecovery("1:999/2", options);
            var resumed = new FTS1MemoryStream(header.concat([6], second, [4]));
            var file = link.receive(resumed, options);
            done(true);
            if (resumed.output[1] !== 0x16 || resumed.output[2] !== 50 ||
                file.data.length !== 200 || file.data[0] !== 1 || file.data[128] !== 4 ||
                directory(system.data_dir+"sealink/*.part").length)
                throw new Error("SEAlink restart failed");
        """
        result = self.run_js(self.caller, "-r", script)
        self.assertEqual(result.returncode, 0, result.stdout)

    @unittest.skipUnless(socket.has_ipv6, "requires IPv6 loopback")
    def test_binkit_ipv6_only(self):
        service = 'load("sockdefs.js");' + LISTENER.replace("fts1mailer.js", "binkit.js").replace(
            "new Socket()", 'new Socket(SOCK_STREAM, "binkp", true)').replace('"127.0.0.1"', '"::1"')
        (self.answer / "ctrl/accept.js").write_text(service)
        with (self.answer / "ctrl/sbbsecho.ini").open("a") as f:
            f.write("SessionPwd=shared\n")
        (self.caller / "out/03e70002.cut").write_bytes(b"IPv6")

        def call(port):
            self.nodelist(f"INA:[::1],INO4,IBN:{port}", "SessionPwd=shared")
            return self.run_js(self.caller, "binkit.js", "-l", "1:999/2")

        self.exchange(binkit=call)
        received, = (self.answer / "secure").glob("*.pkt")
        self.assertEqual(received.read_bytes(), b"IPv6")

    def test_binkit_extensions(self):
        (self.answer / "ctrl/accept.js").write_text(LISTENER.replace("fts1mailer.js", "binkit.js"))
        with (self.answer / "ctrl/sbbsecho.ini").open("a") as f:
            f.write("SessionPwd=shared\n[BinkP]\nPLZ=true\nCRC=true\n")
        payload = bytes(range(256)) * 300
        (self.caller / "out/03e70002.cut").write_bytes(payload)
        (self.answer / "out/03e70001.hut").write_bytes(payload[::-1])

        def call(port):
            self.nodelist(f"IBN:{port}", "SessionPwd=shared")
            config = self.caller / "ctrl/sbbsecho.ini"
            config.write_text(config.read_text().replace("[BinkP]", "[BinkP]\nPLZ=true\nCRC=true"))
            return self.run_js(self.caller, "binkit.js", "-l", "1:999/2")

        self.exchange(binkit=call)
        received, = (self.answer / "secure").glob("*.pkt")
        self.assertEqual(received.read_bytes(), payload)
        pickup, = (self.caller / "secure").glob("*.pkt")
        self.assertEqual(pickup.read_bytes(), payload[::-1])

    def test_binkit_request_capabilities(self):
        (self.answer / "ctrl/accept.js").write_text(LISTENER.replace("fts1mailer.js", "binkit.js"))
        with (self.answer / "ctrl/sbbsecho.ini").open("a") as f:
            f.write("SessionPwd=shared\n")
        ini = self.caller / "ctrl/sbbsecho.ini"
        base = ini.read_text()
        req = self.caller / "out/03e70002.req"
        actions = b"ORDINARY.ZIP\rUPDATE.* !PASS -123\r"
        req.write_bytes(actions)
        for flag in ("XW", "XX"):
            def call(port):
                ini.write_text(base)
                self.nodelist(f"IBN:{port},{flag}", "SessionPwd=shared")
                return self.run_js(self.caller, "binkit.js", "-l", "1:999/2")

            self.exchange(binkit=call)
            if flag == "XW":
                self.assertEqual(req.read_bytes(), actions)
            else:
                self.assertFalse(req.exists())

    def test_fallback_request_capabilities(self):
        # Both the nodelist and the live EMSI session must permit the request.
        ini = self.caller / "ctrl/sbbsecho.ini"
        base = ini.read_text()
        req = self.caller / "out/03e70002.req"
        actions = b"TEST.ZIP +123\r"
        req.write_bytes(actions)
        for flag, allow in (("XW", True), ("XA", False), ("XX", True)):
            def call(port):
                ini.write_text(base)
                self.nodelist(f"IFC:{port},{flag}", "SessionPwd=00123\nBinkpAllowPlainAuth=true")
                return self.run_js(self.caller, "binkit.js", "-l", "1:999/2")

            self.exchange(binkit=call, allow_freq=allow)
            if allow and flag == "XX":
                self.assertFalse(req.exists())
            else:
                self.assertEqual(req.read_bytes(), actions)

    @unittest.skipUnless(os.name == "posix", "uses a local shell SRIF processor")
    def test_srif_updates(self):
        ctrl = self.caller / "ctrl"
        (ctrl / "capture.sh").write_text(
            'set -eu\n'
            'list=$(sed -n "s/^RequestList //p" "$1" | tr -d "\\r")\n'
            'cp "$list" received.req\n')
        result = self.run_js(self.caller, "-r", r"""
            load("fts1/mailer.js");
            var provider = new FTS1SrifProvider({command:"/bin/sh capture.sh",
                directory:"../data/sysop's requests", maximumBytes:1024, maximumFiles:3,
                remoteAddress:"1:999/2"});
            provider.resolve([{filename:"TEST.ZIP",password:"PASS",timestamp:123},
                {filename:"OTHER.ZIP",timestamp:200,through:true}]);
        """)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual((ctrl / "received.req").read_text().splitlines(),
                         ["TEST.ZIP !PASS +123", "OTHER.ZIP -200"])
        self.assertFalse(list((self.caller / "data/sysop's requests").iterdir()))

    def test_freqit_updates(self):
        ctrl = self.caller / "ctrl"
        (ctrl / "freqit.ini").write_text("Dirs=files\nMaxFiles=1\n[latest]\nDir=files\nMatch=*.ZIP\n")
        for name, date in (("OLD.ZIP", 100), ("NEW.ZIP", 200)):
            path = ctrl / name
            path.write_bytes(b"test")
            os.utime(path, (date, date))
        result = self.run_js(self.caller, "-r", r"""
            load("fts1/mailer.js");
            FREQIT.dircache.files = [{name:"OLD.ZIP", path:"OLD.ZIP", uldate:100},
                {name:"NEW.ZIP", path:"NEW.ZIP", uldate:200}];
            var provider = new FTS1FreqitProvider({maximumFiles:5, maximumBytes:1024});
            function check(line, expected) {
                var parsed = FTS1Legacy.parseReq(line);
                var files = provider.resolve(parsed.requests).map(function(f) { return f.name; });
                if (files.join() !== expected) throw new Error(line + " gave " + files);
            }
            check("*.ZIP +100", "NEW.ZIP");
            check("*.ZIP -100", "OLD.ZIP");
            check("LATEST +200", "");
            check("LATEST -200", "NEW.ZIP");
            check("OLD.ZIP +100\rOLD.ZIP", "OLD.ZIP");
            check("*.ZIP -99", "");
            check("*.ZIP +200", "");
            var req = "mixed.req", f = new File(req);
            f.open("w"); f.write("OLD.ZIP\rNEW.ZIP +200\r"); f.close();
            if (FTNRequest.canSend(req, {flags:{XR:true}}, true) ||
                FTNRequest.canSend(req, {flags:{XX:true}}, true) ||
                FTNRequest.canSend(req, {flags:{}}, false) ||
                !FTNRequest.canSend(req, {flags:{XP:true}}, true))
                throw new Error("Incorrect request capabilities");
            f.open("w"); f.write("OLD.ZIP -123\r"); f.close();
            if (FTNRequest.canSend(req, {flags:{XA:true}}, true))
                throw new Error("Cannot send negative update via Bark");
        """)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_binkit_primary(self):
        (self.answer / "ctrl/accept.js").write_text(LISTENER.replace("fts1mailer.js", "binkit.js"))
        with (self.answer / "ctrl/sbbsecho.ini").open("a") as f:
            f.write("SessionPwd=shared\n")
        payload = b"BinkP first"
        (self.caller / "out/03e70002.cut").write_bytes(payload)
        (self.caller / "out/03e70002.hut").write_bytes(b"hold")
        (self.caller / "out/03e70002.hlo").write_text("^../hold.dat\n")
        (self.caller / "hold.dat").write_bytes(b"hold attachment")
        (self.answer / "out/03e70001.hut").write_bytes(b"pickup")

        def call(port):
            with socket.socket() as refused:
                refused.bind(("127.0.0.1", 0))
                self.nodelist(f"IBN:{refused.getsockname()[1]},IBN:{port},IFC:{port}", "SessionPwd=shared")
                result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
                self.assertIn(f"Connection to 127.0.0.1:{refused.getsockname()[1]} failed", result.stdout)
                return result

        stats = self.exchange(binkit=call)
        self.assertNotIn("info.transport", stats)
        self.assertIn("successful_callouts = 1", stats)
        received, = (self.answer / "secure").glob("*.pkt")
        self.assertEqual(received.read_bytes(), payload)
        self.assertEqual((self.caller / "hold.dat").read_bytes(), b"hold attachment")
        self.assertEqual(sorted(p.suffix for p in (self.caller / "out").iterdir()), [".hlo", ".hut"])
        pickup, = (self.caller / "secure").glob("*.pkt")
        self.assertEqual(pickup.read_bytes(), b"pickup")

    def test_binkit_legacy_config(self):
        # A NodeList and even a separate FTS1 config must not change old callouts.
        with socket.socket() as refused, socket.socket() as trap:
            refused.bind(("127.0.0.1", 0))
            port = refused.getsockname()[1]
            trap.bind(("127.0.0.1", 0))
            trap.listen()
            self.nodelist(f"IBN:{port},IFC:{trap.getsockname()[1]}", opt_in=False)
            ctrl = self.caller / "ctrl"
            (ctrl / "fts1.ini").write_text("[Mailer]\nTimeout=5\n")
            nodes = ctrl / "nodes"
            listing = nodes.read_text().replace("\n\n", "\n")
            for keyword in ("Down", ""):
                nodes.write_text(listing.replace("\n,2,", f"\n{keyword},2,"))
                result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
                self.assertEqual(result.returncode, 0, result.stdout)
                self.assertIn(f"Connection to 127.0.0.1:{port} failed", result.stdout)
                self.assertNotIn("FTS1", result.stdout)
                self.assertFalse(select.select([trap], [], [], 0)[0])

    def test_binkit_call_windows(self):
        # Use a non-FidoNet domain with no implicit zone mail hour, so the
        # closed-window cases are independent of the test machine's clock.
        with socket.socket() as refused:
            refused.bind(("127.0.0.1", 0))
            port = refused.getsockname()[1]
            ctrl = self.caller / "ctrl"
            self.nodelist(f"IBN:{port},IFC:{port}",
                          f"BinkpHost=127.0.0.1\nBinkpPort={port}\nBinkpPoll=true\n"
                          "FTS1Fallback=false\nStatus=Crash\nDirect=true\nOutbox=../box")
            ini = ctrl / "sbbsecho.ini"
            ini.write_text(ini.read_text().replace("domain:fidonet", "domain:other"))
            (self.caller / "box").mkdir()
            (self.caller / "box/test").write_bytes(b"private")
            nodes = ctrl / "nodes"
            listing = nodes.read_text()
            stats = self.caller / "data/binkstats.ini"
            for ext, keyword, flags in (("cut", "", "TAA"), ("dlo", "Down", "CM"),
                                        ("iut", "Hold", "CM"), ("out", "Pvt", "CM"),
                                        ("flo", "", "CM,LO")):
                packet = self.caller / f"out/03e70002.{ext}"
                packet.write_bytes(b"queued")
                nodes.write_text(listing.replace("\n,2,", f"\n{keyword},2,")
                                 .replace("CM,INA", flags + ",INA"))
                for args in (("-p",), ("-l", "1:999/2")):
                    result = self.run_js(self.caller, "binkit.js", *args)
                    self.assertEqual(result.returncode, 0, result.stdout)
                    self.assertNotIn("failed_callouts", stats.read_text(), result.stdout)
                    self.assertFalse(packet.with_suffix(".bsy").exists())
                    self.assertEqual(packet.read_bytes(), b"queued")
                packet.unlink()
            nodes.write_text(listing.replace("CM,INA", "ICM,INA"))
            result = self.run_js(self.caller, "binkit.js", "-p")
            self.assertIn("failed_callouts = 1", stats.read_text(), result.stdout)

    def test_binkit_hold_and_listed_only(self):
        with socket.socket() as refused:
            refused.bind(("127.0.0.1", 0))
            self.nodelist(f"LO,IFC:{refused.getsockname()[1]}")
            packet = self.caller / "out/03e70002.out"
            packet.write_bytes(b"held")
            hold = packet.with_suffix(".hld")
            hold.write_text(str(int(time.time()) + 600))
            stats = self.caller / "data/binkstats.ini"
            for held in (True, False):
                result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
                self.assertEqual(result.returncode, 0, result.stdout)
                self.assertNotIn("failed_callouts", stats.read_text())
                self.assertNotIn("info.transport", stats.read_text())
                self.assertFalse(packet.with_suffix(".bsy").exists())
                self.assertEqual(packet.read_bytes(), b"held")
                if held:
                    hold.unlink()

    def test_binkit_policy(self):
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")
        with socket.socket() as refused, socket.socket() as trap:
            refused.bind(("127.0.0.1", 0))
            trap.bind(("127.0.0.1", 0))
            trap.listen()
            trap.settimeout(.1)
            self.nodelist(f"IBN:{refused.getsockname()[1]},IFC:{trap.getsockname()[1]}",
                          "BinkpAllowPlainText=false\nSessionPwd=private")
            result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
            self.assertIn("separate FTS1 password", result.stdout)
            self.assertFalse(packet.with_suffix(".bsy").exists())
            busy = packet.with_suffix(".bsy")
            busy.write_bytes(b"other")
            self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
            self.assertEqual(busy.read_bytes(), b"other")
            with self.assertRaises(socket.timeout):
                trap.accept()
        self.assertEqual(packet.read_bytes(), b"queued")

    def reserve_mail(self, home):
        # Exercise both sides of midnight without changing the host clock.
        with (home / "ctrl/sbbsecho.ini").open("a") as f:
            f.write("[FidoNet]\nMailOnlyUTC=00:00-12:00,12:00-00:00\n")

    @unittest.skipUnless(SEXPOTS and hasattr(os, "openpty"), "requires SEXPOTS and a pseudo-terminal")
    def test_sexpots_mail_hour(self):
        self.reserve_mail(self.answer)
        master, bbs, proc = self.start_gateway(prompt="Select")
        self.serial_until(master, b"**EMSI_REQA77E\r", proc)
        os.write(master, b"1Alice\r")
        output = proc.communicate(timeout=5)[0]
        self.assertEqual(proc.returncode, 0, output)
        self.assertNotIn("Answer script failed", output)
        self.assertFalse(select.select([bbs], [], [], 0)[0])

    def test_mailer_policy_sections(self):
        ini = self.caller / "ctrl/sbbsecho.ini"
        legacy = ("[FidoNet]\nMailOnlyUTC=09:00-10:00\nVerifyMailOnly=true\n"
                  "NodeListMaxDays=10\nInhibitStaleModem=true\nZone2MailUTC=02:30-03:30\n"
                  "Zone3MailUTC=17:00-18:00\n")
        root = ("MailOnlyUTC=\nVerifyMailOnly=false\nNodeListMaxDays=20\n"
                "InhibitStaleModem=false\nzone2mailutc=02:00-03:00\n")
        script = ('load("fido_syscfg.js"); var c = new SBBSEchoCfg();'
                  'writeln(JSON.stringify([c.mail_periods, c.verify_mail_only, c.list_age_days,'
                  'c.inhibit_stale, c.zone_periods[2], c.zone_periods[3]]));')
        for settings, expected in (
                (legacy, ["09:00-10:00", True, 10, True, "02:30-03:30", "17:00-18:00"]),
                (root + legacy, ["", False, 20, False, "02:00-03:00", "17:00-18:00"])):
            ini.write_text(settings)
            result = self.run_js(self.caller, "-r", script)
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertEqual(json.loads(result.stdout.strip()), expected)

    def test_stale_list_modem(self):
        self.nodelist("CM", "FTS1Modem=true\nBinkpAllowPlainAuth=true\nSessionPwd=00123",
                      phone="1-555-010-0000")
        ctrl = self.caller / "ctrl"
        with (ctrl / "sbbsecho.ini").open("a") as f:
            f.write("[FidoNet]\nInhibitStaleModem=true\nNodeListMaxDays=10\n")
        (ctrl / "fts1.ini").write_text("[Modem]\nEnabled=true\nDevice=absent\n")
        nodes = ctrl / "nodes"
        listing = nodes.read_text()
        nodes.write_text(";A Test 1999 001 : 00000\n" + listing)
        result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("modem dialing disabled", result.stdout)
        self.assertNotIn("Cannot open modem absent", result.stdout)
        nodes.write_text(listing)
        result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
        self.assertIn("Cannot open modem absent", result.stdout)

    def test_mail_hour_inbound(self):
        self.reserve_mail(self.answer)
        with (self.answer / "ctrl/sbbsecho.ini").open("a") as f:
            f.write("VerifyMailOnly=true\n")
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"bundle masquerading as a packet")
        self.exchange(success=False)
        self.assertTrue(packet.exists())
        self.assertFalse(list((self.answer / "secure").iterdir()))
        self.assertFalse((self.answer / "data/fidoin.now").exists())
        (self.answer / "ctrl/accept.js").write_text(LISTENER.replace("fts1mailer.js", "binkit.js"))
        ini = self.answer / "ctrl/sbbsecho.ini"
        ini.write_text(ini.read_text().replace("PacketPwd=PKTPASS", "SessionPwd=shared"))

        def call(port):
            self.nodelist(f"IBN:{port}", "SessionPwd=shared")
            return self.run_js(self.caller, "binkit.js", "-l", "1:999/2")

        self.exchange(binkit=call)
        self.assertTrue(packet.exists())
        self.assertFalse(list((self.answer / "secure").iterdir()))
        self.assertFalse((self.answer / "data/fidoin.now").exists())

    def test_mail_hour_fallback(self):
        # Exercise a call with a local schedule but outside the local event.
        result = self.run_js(self.caller, "-r", PACKET)
        self.assertEqual(result.returncode, 0, result.stdout)
        packet = self.caller / "out/03e70002.out"
        expected = packet.read_bytes()

        def call(port):
            self.nodelist(f"IFC:{port}")
            start = (time.gmtime().tm_hour + 2) % 24
            with (self.caller / "ctrl/sbbsecho.ini").open("a") as f:
                f.write(f"[FidoNet]\nMailOnlyUTC={start:02}:00-{start:02}:30\n")
            return self.run_js(self.caller, "binkit.js", "-l", "1:999/2")

        self.exchange(binkit=call, unknown=True)
        received, = (self.answer / "in").glob("*.pkt")
        self.assertEqual(received.read_bytes(), expected)
        self.assertFalse(packet.exists())

    def test_mail_hour_classic(self):
        self.reserve_mail(self.caller)
        self.reserve_mail(self.answer)
        result = self.run_js(self.caller, "-r", PACKET)
        self.assertEqual(result.returncode, 0, result.stdout)
        packet = self.caller / "out/03e70002.out"
        expected = packet.read_bytes()
        echo = self.caller / "out/03e70002.cut"
        body = 58 + 34
        for _ in range(3):
            body = expected.index(b"\0", body) + 1
        echo.write_bytes(expected[:-2] + expected[58:body] + b"AREA:TEST\r" + expected[body:])
        for home, node in ((self.caller, 2), (self.answer, 1)):
            (home / "echo.mo0").write_bytes(b"bundle")
            (home / f"out/03e7000{node}.flo").write_text("^../echo.mo0\n")
        self.exchange("fts1", unknown=True)
        self.assertEqual((self.answer / "in/MAIL.PKT").read_bytes(), expected)
        self.assertFalse(packet.exists())
        self.assertIn(b"AREA:TEST", echo.read_bytes())
        for home in (self.caller, self.answer):
            self.assertTrue((home / "echo.mo0").exists())
            self.assertFalse(list((home / "secure").iterdir()))

    def test_binkit_mail_hour(self):
        (self.answer / "ctrl/accept.js").write_text(LISTENER.replace("fts1mailer.js", "binkit.js"))
        with (self.answer / "ctrl/sbbsecho.ini").open("a") as f:
            f.write("SessionPwd=shared\n")
        self.reserve_mail(self.answer)
        with (self.answer / "ctrl/sbbsecho.ini").open("a") as f:
            f.write("VerifyMailOnly=true\n")
        hold = self.answer / "out/03e70001.hut"
        hold.write_bytes(b"opaque pickup")
        bundle = self.caller / "bundle.mo0"
        bundle.write_bytes(b"echomail")
        (self.caller / "out/03e70002.clo").write_text("^../bundle.mo0\n")
        packet = self.caller / "out/03e70002.out"

        def call(port):
            self.nodelist(f"IBN:{port}", "SessionPwd=shared")
            self.reserve_mail(self.caller)
            result = self.run_js(self.caller, "binkit.js", "-l", "1:999/2")
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertNotIn("callouts =", (self.caller / "data/binkstats.ini").read_text())
            result = self.run_js(self.caller, "-r", PACKET)
            self.assertEqual(result.returncode, 0, result.stdout)
            return self.run_js(self.caller, "binkit.js", "-l", "1:999/2")

        self.exchange(binkit=call)
        self.assertFalse(packet.exists())
        received, = (self.answer / "secure").glob("*.pkt")
        self.assertIn(b"Test message body", received.read_bytes())
        self.assertEqual(hold.read_bytes(), b"opaque pickup")
        self.assertEqual(bundle.read_bytes(), b"echomail")
        self.assertFalse(list((self.caller / "secure").iterdir()))

    def test_spool_configuration(self):
        config = self.caller / "ctrl/fts1.ini"
        config.write_text("[Mailer]\n")
        result = self.run_js(self.caller, "fts1mailer.js", "-P")
        self.assertEqual(result.returncode, 0, result.stdout)
        probe = json.loads(result.stdout)
        self.assertEqual(probe["backend"], "sbbsecho")
        self.assertEqual(Path(probe["capabilities"]["outbound"]), self.caller / "out")
        config.write_text("[Mailer]\n[old]\nBackend=unavailable\n")
        result = self.run_js(self.caller, "fts1mailer.js", "-P")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Only SBBSecho is supported", result.stdout)

    def test_classic_wire(self):
        """Independent FTS-0001 receiver. Drop TSYNC, refuse the second file header."""
        payload = b"wire test\x00\xff"
        for name in ("one.bin", "two.bin"):
            (self.caller / name).write_bytes(payload)
        (self.caller / "out/03e70002.flo").write_text("^../one.bin\n^../two.bin\n")
        (self.caller / "out/03e70002.req").write_bytes(b"TEST.ZIP !PASS +123\r\n")
        with socket.socket() as server:
            server.bind(("127.0.0.1", 0))
            server.listen()
            server.settimeout(6)
            (self.caller / "ctrl/fts1.ini").write_text(
                "[Mailer]\nTimeout=6\n[node:1:999/2]\nProtocol=fts1\nBarkRequests=true\nPassword=00123\n"
                f"Host=127.0.0.1\nPort={server.getsockname()[1]}\n")
            client = subprocess.Popen([JSEXEC, "fts1mailer.js", "-a", "1:999/2"],
                                      **self.runtime(self.caller))
            try:
                with server.accept()[0] as peer:
                    peer.settimeout(5)

                    def read(size):
                        data = bytearray()
                        while len(data) < size:
                            chunk = peer.recv(size - len(data))
                            self.assertTrue(chunk, "unexpected disconnect")
                            data.extend(chunk)
                        return bytes(data)

                    def block(marker=1, crc=True):
                        self.assertEqual(read(3), bytes([marker, int(marker == 1),
                                                       254 if marker == 1 else 255]))
                        body = read(128)
                        if crc:
                            self.assertEqual(read(2), struct.pack(">H", binascii.crc_hqx(body, 0)))
                        else:
                            self.assertEqual(read(1), bytes([sum(body) & 255]))
                        return body

                    def finish():
                        peer.sendall(b"\x06")
                        self.assertEqual(read(1), b"\x04")
                        peer.sendall(b"\x06\x15")

                    self.assertEqual(read(4), b"\r \r ")
                    start = time.monotonic()
                    peer.sendall(b"Classic receiver\r\n")
                    self.assertEqual(read(1), b"\xae")
                    self.assertGreaterEqual(time.monotonic() - start, .49)
                    start = time.monotonic()
                    peer.sendall(b"noise")
                    self.assertEqual(read(1), b"\xae")
                    self.assertGreaterEqual(time.monotonic() - start, 1.8)
                    peer.sendall(b"C")
                    self.assertEqual(block()[18:20], b"\x02\0")
                    finish()
                    for name in (b"ONE", b"TWO"):
                        self.assertEqual(read(1), b"\x06")
                        filename = name.ljust(8) + b"BIN"
                        for ch in filename:
                            self.assertEqual(read(1), bytes([ch]))
                            peer.sendall(b"\x06")
                        self.assertEqual(read(1), b"\x1a")
                        peer.sendall(bytes([(sum(filename) + 26) & 255]))
                        self.assertEqual(read(1), b"\x06")
                        peer.sendall(b"C")
                        header = block(22, False)
                        self.assertEqual(header[:4], struct.pack("<I", len(payload)))
                        self.assertEqual(header[8:24].upper(), (name + b".BIN").ljust(16))
                        self.assertEqual(header[41:], b"\x01" + bytes(86))
                        if name == b"TWO":
                            peer.sendall(b"C")
                            self.assertEqual(block(22, False), header)
                            peer.sendall(b"\x15")
                        else:
                            peer.sendall(b"\x06")
                        self.assertEqual(block(crc=name == b"ONE"), payload.ljust(128, b"\x1a"))
                        finish()
                    self.assertEqual(read(1), b"\x04")
                    peer.sendall(b"\x05")
                    request = b"TEST.ZIP 123 PASS"
                    wire = b"\x06" + request + b"\x03" + struct.pack("<H", binascii.crc_hqx(request, 0))
                    self.assertEqual(read(len(wire)), wire)
                    peer.sendall(b"\x15")
                    self.assertEqual(read(len(wire)), wire)
                    peer.sendall(b"\x06")
                    self.assertEqual(read(1), b"\x15")
                    peer.sendall(b"\x04\x05")
                    self.assertEqual(read(1), b"\x17")
                output = client.communicate(timeout=6)[0]
                self.assertEqual(client.returncode, 0, output)
                self.assertFalse(list((self.caller / "out").iterdir()))
            finally:
                if client.poll() is None:
                    client.kill()
                    client.communicate()

    def test_bidirectional(self):
        payload = bytes(range(256)) * 17 + b"\0"
        for mode in ("auto", "yoohoo", "fts1"):
            with self.subTest(mode=mode):
                for n, home in enumerate((self.caller, self.answer), 1):
                    (home / "bundle.mo0").write_bytes(payload + bytes([n]))
                    (home / f"out/03e7000{3-n}.flo").write_bytes(b"^../bundle.mo0\r\n")
                result = self.exchange(mode)
                self.assertEqual(result["mode"], "emsi" if mode == "auto" else mode)
                if mode == "auto":
                    self.assertEqual(result["protocol"], "TCP")
                for n, home in enumerate((self.caller, self.answer), 1):
                    bundle = home / "secure/bundle.mo0"
                    self.assertEqual(bundle.read_bytes(), payload + bytes([3-n]))
                    bundle.unlink()
                    self.assertFalse((home / "bundle.mo0").exists())
                    self.assertFalse(list((home / "out").iterdir()))
                    self.assertTrue((home / "data/fidoin.now").exists())
                    if mode == "fts1":
                        self.assertEqual((home / "secure/MAIL.PKT").stat().st_size, 60)

    def test_nonsecure_inbound(self):
        hold = self.answer / "out/03e70001.hut"
        hold.write_bytes(b"private")
        self.exchange("fts1", unknown=True)
        self.assertTrue((self.answer / "in/MAIL.PKT").exists())
        self.assertEqual(hold.read_bytes(), b"private")
        self.assertFalse(list((self.answer / "secure").iterdir()))
        self.assertFalse(list((self.caller / "secure").iterdir()))

    def test_zone_and_point(self):
        # Use the same address parser and domain mapping as BinkIT.
        config = self.caller / "ctrl/fts1.ini"
        config.write_text("[Mailer]\n")
        with (self.caller / "ctrl/sbbsecho.ini").open("a") as f:
            f.write("[domain:other]\nZones=42\nOutboundRoot=../other\n")
        result = self.run_js(self.caller, "-r", """
            load("fidocfg.js");
            load("fts1/config.js");
            load("fts1/bso.js");
            var bso = new FTS1BsoBackend(new FTS1Config());
            writeln(bso.prefix("42:1234/10.12@other"));
        """)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(result.stdout.strip(), str(self.caller / "other.02a/04d2000a.pnt/0000000c."))

    def test_seat(self):
        data = bytes(range(256)) * 4
        source = self.caller / "Mixed Name.PKT"
        source.write_bytes(data)
        out = self.caller / "out"
        target = self.answer / "in"

        def seat(*args):
            return self.run_js(self.caller, "seat.js", *map(str, args))

        result = seat("encode", "a@example.org", "b@example.org", source, out, 257)
        self.assertEqual(result.returncode, 0, result.stdout)
        parts = sorted(out.glob("*.eml"), reverse=True)
        self.assertEqual(len(parts), 4)
        for part in parts:
            lines = part.read_bytes().split(b"\r\n")
            start = lines.index(b"begin 644 Mixed Name.PKT") + 1
            chunk = b"".join(binascii.a2b_uu(line) for line in lines[start:-3])
            self.assertIn(f"Ftn-Seg-Crc32: {binascii.crc32(chunk):08X}".encode(), lines)
        for invalid in (parts[1:], parts[1:] + [parts[-1]]):
            self.assertNotEqual(seat("decode", target, *invalid).returncode, 0)
        intact = parts[0].read_bytes()
        parts[0].write_bytes(intact.replace(b"Ftn-Seg-Crc32: ", b"Ftn-Seg-Crc32: 0"))
        self.assertNotEqual(seat("decode", target, *parts).returncode, 0)
        self.assertFalse(list(target.iterdir()))
        parts[0].write_bytes(intact)
        result = seat("decode", target, *parts)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual((target / source.name).read_bytes(), data)
        self.assertNotEqual(seat("decode", target, *parts).returncode, 0)

    @unittest.skipUnless(ECHOCFG, "requires EchoCfg with TRACE support")
    def test_echocfg_transit_trace(self):
        ini = self.answer / "ctrl/sbbsecho.ini"
        original = ini.read_text()
        for extra in ("", "; Local settings\nMailOnlyUTC=09:00-10:00\n"):
            neighbor = "  [Other]\nKeep=untouched\n"
            ini.write_text(original + "[FidoNet]\nTraceTransitPing=true\n" + extra + "\n" + neighbor)
            # Select NetMail Settings, Trace Transit PING, No, then quit and save.
            result = subprocess.run([ECHOCFG, "-iD", ini.name], input="4\n13\n2\nq\nq\n1\n",
                                    timeout=10, **self.runtime(self.answer))
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertRegex(result.stdout, r"Trace Transit PING +Yes")
            saved = ini.read_text()
            self.assertIn("TraceTransitPing = false", saved.split("[", 1)[0])
            self.assertEqual(saved.count("TraceTransitPing"), 1)
            self.assertIn(neighbor, saved)
            self.assertEqual("[FidoNet]" in saved, bool(extra))
            if extra:
                self.assertIn("[FidoNet]\n" + extra, saved)

    @unittest.skipUnless(SBBSECHO, "requires an SBBSecho build with TRACE support")
    def test_transit_trace(self):
        # Packet to node 2, message passing through to node 3.
        script = PACKET.replace("1:999/2@fidonet", "1:999/3@fidonet").replace('toUser:"Sysop"', 'toUser:"pInG"')
        result = self.run_js(self.caller, "-r", script)
        self.assertEqual(result.returncode, 0, result.stdout)
        raw = (self.caller / "out/03e70002.out").read_bytes()
        via = b"\x01Via 1:999/1@fidonet 20261201.023401.UTC test\r"
        raw = raw[:-3] + via + raw[-3:]
        ini = self.answer / "ctrl/sbbsecho.ini"
        original = ini.read_text()
        legacy = "[FidoNet]\nTraceTransitPing=true\n"
        for root, section, sender, report in (
                ("", "", b"Mailer", False),
                ("TraceTransitPing=true\n", "", b"Mailer", True),
                ("TraceTransitPing=true\n", "", b"PING", False),
                ("", legacy, b"Mailer", True),
                ("TraceTransitPing=\n", legacy, b"Mailer", False),
                ("TraceTransitPing=false\n", legacy, b"Mailer", False)):
            ini.write_text(root + original + section)
            (self.answer / "secure/test.pkt").write_bytes(raw.replace(b"Mailer\0", sender + b"\0"))
            result = subprocess.run([SBBSECHO, "-ncemtq"], timeout=30, **self.runtime(self.answer))
            self.assertEqual(result.returncode, 0, result.stdout)
            files = list((self.answer / "netmail").glob("*.msg"))
            self.assertEqual(len(files), 2 if report else 1, result.stdout)
            forwarded = [p.read_bytes() for p in files if p.read_bytes()[36:41] == b"pInG\0"]
            self.assertEqual(len(forwarded), 1)
            self.assertIn(via.rstrip(b"\r"), forwarded[0])
            self.assertIn(b"Test message body", forwarded[0])
            if len(files) == 2:
                trace, = [p.read_bytes() for p in files if p.read_bytes() not in forwarded]
                self.assertEqual(trace[36:43], b"Mailer\0")
                self.assertIn(b">Via 1:999/1", trace)
                self.assertNotIn(b"Test message body", trace)
                self.assertIn(b"1:999/3", trace)
            for path in files:
                path.unlink()

    def test_return_netmail(self):
        self.nodelist("CM")
        msg = self.caller / "netmail/1.msg"
        original = struct.pack("<36s36s72s20s13H", b"Alice", b"Bob", b"Transit",
                               b"01 Jan 26  00:00:00", 0, 3, 2, 0, 999, 999,
                               1, 1, 0, 0, 0, 1, 0) + (
                                   b"\x01INTL 1:999/3 1:999/2\rPrivate contents\r\x01Via test\r\0")
        msg.write_bytes(original)

        def attempt(origin="1:999/2", reason="Route withdrawn"):
            return self.run_js(self.caller, "return-netmail.js", str(msg), origin, reason)

        for result in (attempt("1:999/4"), attempt(reason=""), attempt(reason="unsafe\rcontrol")):
            self.assertNotEqual(result.returncode, 0, result.stdout)
            self.assertEqual(msg.read_bytes(), original)
        backup = msg.with_suffix(".msg.unforwarded")
        backup.write_bytes(b"busy")
        self.assertNotEqual(attempt().returncode, 0)
        self.assertEqual(msg.read_bytes(), original)
        backup.unlink()
        result = attempt()
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(backup.read_bytes(), original)
        returned = msg.read_bytes()
        self.assertEqual(returned[36:42], b"Sysop\0")
        self.assertIn(b"\x01INTL 1:999/2 1:999/1\r", returned)
        self.assertIn(b"Route withdrawn", returned)
        self.assertIn(b"> Private contents", returned)
        self.assertNotIn(b"\r\x01Via", returned)
        self.assertNotEqual(attempt("1:999/1").returncode, 0)
        self.assertEqual(msg.read_bytes(), returned)
        if SBBSECHO:
            result = subprocess.run([SBBSECHO, "-pncemt"], timeout=30, **self.runtime(self.caller))
            self.assertEqual(result.returncode, 0, result.stdout)
            packet = (self.caller / "out/03e70002.out").read_bytes()
            self.assertEqual(packet[68] & 1, 1)
            self.assertIn(b"Sysop\0Synchronet\0Undeliverable NetMail\0", packet)
            self.assertIn(b"Route withdrawn", packet)

    def test_fts1_greeting_types(self):
        # The caller uses a numeric node entry, the answerer a qualified
        # entry. Neither side has queued a packet to use as its greeting.
        caller = self.caller / "ctrl/sbbsecho.ini"
        answer = self.answer / "ctrl/sbbsecho.ini"
        caller.write_text("DefaultPacketType=2e\n" + caller.read_text() + "PacketType=2.2\n")
        answer.write_text("DefaultPacketType=2.2\n" + answer.read_text().replace(
            "[node:1:999/1]", "[node:1:999/1@fidonet]") + "PacketType=2\n")
        (self.answer / "reply.bin").write_bytes(b"pickup")
        (self.answer / "out/03e70001.flo").write_text("^../reply.bin\n")
        self.exchange("fts1")
        greeting = (self.answer / "secure/MAIL.PKT").read_bytes()
        self.assertEqual(len(greeting), 60)
        self.assertEqual(greeting[4:20], struct.pack("<HH8xHH", 0, 0, 2, 2))
        self.assertEqual(greeting[38:54], b"fidonet\0fidonet\0")
        reply = (self.caller / "secure/MAIL.PKT").read_bytes()
        self.assertEqual(len(reply), 60)
        self.assertEqual(reply[16:20], struct.pack("<HH", 0, 2))
        self.assertEqual(reply[38:], bytes(22))
        self.assertEqual((self.caller / "secure/reply.bin").read_bytes(), b"pickup")

    def test_fts1_type22(self):
        # The two peers share a numeric address. Bytes 2-3 and 6-7 of
        # "fidofood" also satisfy the Type-2+ capability word check.
        result = self.run_js(self.caller, "-r", PACKET)
        self.assertEqual(result.returncode, 0, result.stdout)
        packet = self.caller / "out/03e70002.out"
        raw = bytearray(packet.read_bytes())
        struct.pack_into("<HH8xH", raw, 4, 0, 0, 2)
        struct.pack_into("<8s8s", raw, 38, b"fidofood", b"fidonet")
        packet.write_bytes(raw)
        self.exchange("fts1", extra_peer="[node:1:999/1@fidofood]\nPassword=PKTPASS\n")
        received = self.answer / "secure/MAIL.PKT"
        self.assertEqual(received.read_bytes(), raw)
        if SBBSECHO:
            result = subprocess.run([SBBSECHO, "-ncemtq"], timeout=30, **self.runtime(self.answer))
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertIn("type 2.2", result.stdout)
            msg, = (self.answer / "netmail").glob("*.msg")
            self.assertIn(b"Test message body", msg.read_bytes())

    def test_packet(self):
        self.reserve_mail(self.caller)
        self.reserve_mail(self.answer)
        packet = self.caller / "out/03e70002.out"
        if SBBSECHO:
            # fmsghdr_t from src/sbbs3/fidodefs.h, locally authored NetMail.
            header = struct.pack("<36s36s72s20s13H", b"Mailer", b"Sysop", b"Loopback",
                                 b"01 Jan 26  00:00:00", 0, 2, 1, 0, 999, 999,
                                 1, 1, 0, 0, 0, 0x100, 0)
            (self.caller / "netmail/1.msg").write_bytes(header + b"Test message body\r\0")
            result = subprocess.run([SBBSECHO, "-pncemt"], timeout=30, **self.runtime(self.caller))
        else:
            result = self.run_js(self.caller, "-r", PACKET)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertTrue(packet.is_file(), result.stdout)
        expected = packet.read_bytes()
        self.exchange()
        self.assertFalse(packet.exists())
        received, = (self.answer / "secure").glob("*.pkt")
        self.assertEqual(received.read_bytes(), expected)
        if SBBSECHO:
            # Unpack to .msg without importing into a real user's mailbox.
            result = subprocess.run([SBBSECHO, "-ncemtq"], timeout=30, **self.runtime(self.answer))
            self.assertEqual(result.returncode, 0, result.stdout)
            msg, = (self.answer / "netmail").glob("*.msg")
            self.assertIn(b"Test message body", msg.read_bytes())

    def test_queue_actions(self):
        home = self.caller
        flow = home / "out/03e70002.flo"
        flow.write_bytes(b"#../trunc\r\n@../keep\r\n../absent\r\n")
        (home / "trunc").write_bytes(b"truncate me")
        (home / "keep").write_bytes(b"keep me")
        (self.answer / "secure/keep").write_bytes(b"original")
        hold = home / "out/03e70002.hlo"
        hold.write_text("^../keep\n")
        self.exchange()
        self.assertEqual((home / "trunc").stat().st_size, 0)
        self.assertEqual((home / "keep").read_bytes(), b"keep me")
        self.assertEqual((self.answer / "secure/keep").read_bytes(), b"original")
        self.assertEqual((self.answer / "secure/1-keep").read_bytes(), b"keep me")
        self.assertEqual(flow.read_bytes(), b"~../trunc\r\n~../keep\r\n../absent\r\n")
        self.assertTrue(hold.exists())

    def test_refused(self):
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")
        self.exchange(password="123", success=False)
        self.assertEqual(packet.read_bytes(), b"queued")
        busy = packet.with_suffix(".bsy")
        busy.write_bytes(b"another mailer")
        self.exchange(success=False)
        self.assertEqual(busy.read_bytes(), b"another mailer")
        self.assertEqual(packet.read_bytes(), b"queued")
        self.assertFalse(list((self.answer / "secure").iterdir()))

    def test_partial_batch(self):
        # The first file is committed before the second transfer fails.
        flow = self.caller / "out/03e70002.flo"
        flow.write_bytes(b"^../first\n^../reserved.part\n")
        (self.caller / "first").write_bytes(b"accepted")
        (self.caller / "reserved.part").write_bytes(b"retry")
        self.exchange(success=False)
        self.assertEqual((self.answer / "secure/first").read_bytes(), b"accepted")
        self.assertFalse((self.caller / "first").exists())
        self.assertEqual((self.caller / "reserved.part").read_bytes(), b"retry")
        self.assertEqual(flow.read_bytes(), b"~../first\n^../reserved.part\n")
        self.assertFalse(flow.with_suffix(".bsy").exists())

    def test_failed_receive(self):
        packet = self.caller / "out/03e70002.out"
        packet.write_bytes(b"queued")
        secure = self.answer / "secure"
        secure.rmdir()
        secure.touch()
        self.exchange(success=False)
        self.assertEqual(packet.read_bytes(), b"queued")
        self.assertFalse(packet.with_suffix(".bsy").exists())


if __name__ == "__main__":
    unittest.main()
