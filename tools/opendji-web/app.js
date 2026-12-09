// OpenDJI field client — in-page ADB over WebUSB.
// Bundled with esbuild from @yume-chan/adb (MIT) + @yume-chan/adb-daemon-webusb.
//
// v1 scope: connect, terminal, status/log/tune/start/stop/keep-awake actions.
// Full bringup (volatile hook arming, binary pushes) still needs a PC/Pi host —
// run sdr/odji_analog_start.sh there, then control the live unit from here.

import { Adb, AdbDaemonTransport } from "@yume-chan/adb";
import { AdbDaemonWebUsbDeviceManager } from "@yume-chan/adb-daemon-webusb";
import AdbWebCredentialStore from "@yume-chan/adb-credential-web";

const $ = (id) => document.getElementById(id);
const term = $("term");
const creds = new AdbWebCredentialStore("OpenDJI");
let adb = null;

function termWrite(s) {
    term.textContent += s;
    if (term.textContent.length > 200_000)
        term.textContent = term.textContent.slice(-120_000);
    term.scrollTop = term.scrollHeight;
}

function setStatus(state, text) {
    const chip = $("conn");
    chip.textContent = text;
    chip.className = "chip " + state;
    const on = state === "connected";
    for (const id of ["status-card", "actions-card", "term-card"])
        $(id).hidden = !on;
    $("btn-connect").disabled = on;
    $("btn-disconnect").hidden = !on;
}

// ---- ADB plumbing -----------------------------------------------------------

async function openDevice() {
    const manager = AdbDaemonWebUsbDeviceManager.BROWSER;
    if (!manager) { termWrite("WebUSB unavailable in this browser\n"); return; }
    // Already-authorized devices first (no prompt), else the picker.
    let device = (await manager.getDevices())[0];
    if (!device) {
        device = await manager.requestDevice();
        if (!device) { termWrite("no device selected\n"); return; }
    }
    termWrite(`usb: ${device.name || "goggles"} serial=${device.serial}\n`);
    termWrite("auth: if the goggles' screen asks for USB debugging — accept\n");
    const connection = await device.connect();
    const transport = await AdbDaemonTransport.authenticate({
        serial: device.serial,
        connection,
        credentialStore: creds,
    });
    adb = new Adb(transport);
    adb.disconnected.then(() => {
        adb = null;
        setStatus("disconnected", "not connected");
        termWrite("\n[disconnected]\n");
    });
    setStatus("connected", "connected · " + (device.serial || "").slice(0, 8));
    await runText("getprop ro.product.device; id");
}

async function closeDevice() {
    if (!adb) return;
    try { await adb.transport.close(); } catch { /* already gone */ }
}

// ---- command helpers --------------------------------------------------------

async function runText(cmd) {
    if (!adb) { termWrite("not connected\n"); return; }
    termWrite("$ " + cmd + "\n");
    try {
        const out = await adb.subprocess.noneProtocol.spawnWaitText(cmd);
        termWrite(out + (out.endsWith("\n") ? "" : "\n"));
    } catch (e) {
        termWrite("!! " + e + "\n");
    }
}

async function runStream(cmd) {
    if (!adb) { termWrite("not connected\n"); return; }
    termWrite("$ " + cmd + "\n");
    const proc = await adb.subprocess.noneProtocol.spawn(cmd);
    const dec = new TextDecoder();
    try {
        for await (const chunk of proc.output) termWrite(dec.decode(chunk, { stream: true }));
        await proc.exited;
        termWrite("\n");
    } catch (e) {
        termWrite("\n!! " + e + "\n");
    }
}

// ---- device-side commands (mirrors sdr/odji_analog_start.sh) ----------------

const ANT = () => $("opt-ant").value;
const ROUTE = () => $("opt-route").value;

const ACTIONS = {
    odji_status: () =>
        runText("echo '=== daemon ==='; ps -A 2>/dev/null | grep '[s]2_sdr_daemon' || echo 'daemon not running'; " +
                "echo '=== analog.status ==='; cat /data/local/tmp/odji/analog.status 2>/dev/null || echo '(missing)'; " +
                "echo '=== otg ==='; cat /sys/class/typec_usb_0/typec_usb/otg_state 2>/dev/null; ls /data/sysmode/ac103_disable_shutdown 2>/dev/null && echo 'auto power-off: DISABLED'"),
    odji_log: () =>
        runText("tail -40 /data/local/tmp/odji/sdr-daemon.log 2>/dev/null; tail -20 /data/local/tmp/odji/analog.log 2>/dev/null"),
    odji_start: () =>
        runStream("pkill -x s2_sdr_daemon 2>/dev/null; sleep 0.2; " +
                  "nohup /data/local/tmp/s2_sdr_daemon --daemon --route " + ROUTE() +
                  " --ant " + ANT() + " --target n3 >/data/local/tmp/odji/sdr-daemon.log 2>&1 </dev/null & " +
                  "sleep 1.5; tail -5 /data/local/tmp/odji/sdr-daemon.log 2>/dev/null; " +
                  "grep -E '^(link|signal_db|hsync)' /data/local/tmp/odji/analog.status 2>/dev/null || true"),
    odji_stop: () =>
        runStream("pkill -x s2_sdr_daemon 2>/dev/null; " +
                  "rm -f /data/local/tmp/odji/analog-on /data/local/tmp/odji/sdr-canvas.bin; echo stopped"),
    odji_scan: () =>
        runStream("echo search >> /data/local/tmp/odji/analog.cmd 2>/dev/null; echo 'scan requested'"),
    odji_tune: () => {
        const f = $("tune-freq").value.trim();
        if (!f) { termWrite("tune: enter e.g. B8 5866\n"); return; }
        return runStream("echo 'set-mode analog " + f + "' >> /data/local/tmp/odji/analog.cmd; echo queued");
    },
    odji_keepawake: () =>
        runStream("nohup sh -c 'N=/sys/class/typec_usb_0/typec_usb/otg_state; B=$(cat $N 2>/dev/null); " +
                  "mkdir -p /data/sysmode; touch /data/sysmode/ac103_disable_shutdown; " +
                  "while :; do C=$(cat $N 2>/dev/null); [ \"$C\" != \"$B\" ] && echo \"$B\" > $N; sleep 2; done' " +
                  ">/data/local/tmp/keep_awake.log 2>&1 </dev/null & sleep 0.5; " +
                  "cat /data/sysmode/ac103_disable_shutdown >/dev/null 2>&1 && echo 'marker armed'; cat /sys/class/typec_usb_0/typec_usb/otg_state"),
};

// ---- wiring -----------------------------------------------------------------

$("btn-connect").addEventListener("click", () => openDevice().catch((e) => {
    termWrite("connect failed: " + e + "\n");
    setStatus("disconnected", "connect failed");
}));
$("btn-disconnect").addEventListener("click", () => closeDevice());
for (const btn of document.querySelectorAll("[data-cmd]")) {
    btn.addEventListener("click", () => ACTIONS[btn.dataset.cmd]().catch((e) => termWrite("!! " + e + "\n")));
}
$("cmd-form").addEventListener("submit", (ev) => {
    ev.preventDefault();
    const v = $("cmd-input").value.trim();
    if (v) { runStream(v); $("cmd-input").value = ""; }
});

setStatus("disconnected", "not connected");
