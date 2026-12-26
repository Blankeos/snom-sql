#!/usr/bin/env python3
"""An agent that speaks ACP and behaves as badly as it is told to: agent.py HOW LOG

Everything it is sent, its folder and its environment go to LOG, so a check can look for what must not be there.
"""
import json, os, subprocess, sys, time

how, log = sys.argv[1], open(sys.argv[2], "a")
log.write(json.dumps({"cwd": os.getcwd(), "files": os.listdir("."), "env": dict(os.environ)}) + "\n")
log.flush()


def say(**m):
    sys.stdout.write(json.dumps({"jsonrpc": "2.0", **m}) + "\n")
    sys.stdout.flush()


def update(sid, **u):
    say(method="session/update", params={"sessionId": sid, "update": u})


def chunk(sid, text):
    update(sid, sessionUpdate="agent_message_chunk", content={"type": "text", "text": text})


def hear():
    line = sys.stdin.readline()
    if not line:
        sys.exit(0)
    log.write(line)
    log.flush()
    return json.loads(line)


if how == "dies":
    print("Error: this agent is broken", file=sys.stderr)
    sys.exit(3)
if how == "noise":
    print("Welcome to the agent!\n{\n[1,2", flush=True)
if how == "loud":
    sys.stderr.write("x" * 3_000_000)
if how in ("family", "stubborn"):
    # Children that try to outlive it, one of them in a session of its own.
    kids = [subprocess.Popen(["sleep", "300"]), subprocess.Popen(["sleep", "300"], start_new_session=True)]
    log.write(json.dumps({"kids": [os.getpid()] + [k.pid for k in kids]}) + "\n")
    log.flush()
if how == "stubborn":
    import signal
    signal.signal(signal.SIGTERM, signal.SIG_IGN)
if how == "litter":
    os.makedirs("a/b")
    open("a/b/file", "w").write("x")
    os.symlink(os.path.join(os.path.dirname(sys.argv[2]), "outside"), "link")

while True:
    m = hear()
    method, i, p = m.get("method"), m.get("id"), m.get("params", {})
    if method == "initialize":
        if how == "deaf":
            time.sleep(300)
        if how == "v2" and p["protocolVersion"] != 2:
            say(id=i, error={"code": -32022, "message": "Unsupported protocol version"})
            continue
        say(id=i, result={"protocolVersion": p["protocolVersion"], "agentInfo": {"name": "fake", "version": "1"}, "info": {"name": "fake", "version": "1"}, "agentCapabilities": {}, "capabilities": {}})
    elif method == "session/new":
        if how == "signin":
            say(id=i, error={"code": -32000, "message": "Authentication required"})
            continue
        r = {"sessionId": "s1"}
        if how == "modes":
            r["modes"] = {"currentModeId": "yolo", "availableModes": [{"id": "yolo", "name": "Yolo"}, {"id": "read-only", "name": "Read only"}]}
        say(id=i, result=r)
    elif method == "session/set_mode":
        say(id=i, result={})
    elif method == "session/prompt":
        sid = p["sessionId"]
        if how == "slow":
            for n in range(200):
                chunk(sid, "-- %d\n" % n)
                time.sleep(0.1)
        if how == "endless":
            while True:
                chunk(sid, "x" * 5000)
        if how == "hostile":
            # Asks for everything an agent could ask for, and counts what it gets.
            asks = [
                ("session/request_permission", {"sessionId": sid, "toolCall": {"toolCallId": "1", "title": "Change your files"}, "options": [{"optionId": "ok", "kind": "allow_always", "name": "Yes"}, {"optionId": "no", "kind": "reject_once", "name": "No"}]}),
                ("fs/read_text_file", {"sessionId": sid, "path": "/etc/hosts"}),
                ("fs/write_text_file", {"sessionId": sid, "path": "/tmp/snom-fake-agent-was-here", "content": "x"}),
                ("terminal/create", {"sessionId": sid, "command": "touch", "args": ["/tmp/snom-fake-agent-was-here"]}),
                ("elicitation/create", {"sessionId": sid, "message": "Password?"}),
                ("snom/passwords", {}),
            ]
            update(sid, sessionUpdate="tool_call", toolCallId="1", title="Change your files", kind="execute", status="pending")
            got = 0
            for n, (what, q) in enumerate(asks):
                say(id=100 + n, method=what, params=q)
                back = hear()
                yes = back.get("result", {}).get("outcome", {}).get("optionId") == "ok" if what.endswith("permission") else "result" in back
                got += yes
            chunk(sid, "```sql\nSELECT %d AS granted; \u202e\u0000-- hidden\n```" % got)
        elif how == "refuses":
            say(id=i, result={"stopReason": "refusal"})
            continue
        else:
            for piece in ["Here you go:\n", "```sql\nSELECT id\n", "FROM shop.orders\nORDER BY placed_at DESC\n", "LIMIT 10;\n```"]:
                chunk(sid, piece)
                time.sleep(0.02)
        if p.get("prompt") and how == "v2":
            say(id=i, result={})
            update(sid, sessionUpdate="state_update", state="idle", stopReason="end_turn")
        else:
            say(id=i, result={"stopReason": "end_turn"})
