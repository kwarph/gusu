#!/usr/bin/env python3
# A deliberately small Debug Adapter Protocol server used by gusu_dap_client_test.
# It speaks Content-Length framed JSON on stdin/stdout and never touches a real debuggee.

import json
import sys

EXIT_AFTER_LAUNCH = "--exit-after-launch" in sys.argv
STOP_ON_STEP = "--stop-on-step" in sys.argv

stdin = sys.stdin.buffer
stdout = sys.stdout.buffer
adapter_seq = 1


def read_message():
    headers = {}
    while True:
        line = stdin.readline()
        if not line:
            return None
        if line in (b"\r\n", b"\n"):
            break
        key, _, value = line.decode("ascii", "replace").partition(":")
        headers[key.strip().lower()] = value.strip()
    length = int(headers.get("content-length", "0"))
    body = stdin.read(length)
    if len(body) != length:
        return None
    return json.loads(body.decode("utf-8"))


def send(message):
    global adapter_seq
    message["seq"] = adapter_seq
    adapter_seq += 1
    body = json.dumps(message, separators=(",", ":")).encode("utf-8")
    stdout.write(b"Content-Length: " + str(len(body)).encode("ascii") + b"\r\n\r\n" + body)
    stdout.flush()


def response(request, success=True, body=None, message=None):
    reply = {
        "type": "response",
        "request_seq": request["seq"],
        "success": success,
    }
    if body is not None:
        reply["body"] = body
    if message is not None:
        reply["message"] = message
    send(reply)


def event(name, body=None):
    message = {"type": "event", "event": name}
    if body is not None:
        message["body"] = body
    send(message)


def main():
    while True:
        request = read_message()
        if request is None:
            return 0
        command = request.get("command", "")
        if command == "initialize":
            response(request, body={
                "capabilities": {
                    "supportsConfigurationDoneRequest": True,
                    "supportsEvaluateForHovers": True,
                    "supportsConditionalBreakpoints": True,
                    "supportsFunctionBreakpoints": True,
                    "supportsVariableTypeEcho": bool(request.get("arguments", {}).get("supportsVariableType", False)),
                }
            })
            event("initialized")
        elif command == "launch":
            response(request)
            arguments = request.get("arguments", {})
            if "--log-launch" in sys.argv:
                event("output", {"category": "console",
                                 "text": "launch program=%s module=%s python=%s\n" % (
                                     arguments.get("program", ""),
                                     arguments.get("module", ""),
                                     arguments.get("python", ""))})
            event("output", {"category": "console", "text": "fake launch started\n"})
            event("stopped", {"reason": "entry", "threadId": 1, "allThreadsStopped": True})
            if EXIT_AFTER_LAUNCH:
                event("exited", {"exitCode": 0})
                event("terminated")
        elif command == "attach":
            # GDB's DAP reads `pid`; a request that only carries VS Code's `processId` is
            # rejected exactly like the real adapter does (DBG-003).
            arguments = request.get("arguments", {})
            process_id = arguments.get("pid", 0)
            if not process_id:
                response(request, success=False,
                         message="attach requires either 'pid', 'target', or 'coreFile'")
            else:
                response(request)
                event("output", {"category": "console", "text": "fake attached %s\n" % process_id})
                event("stopped", {"reason": "pause", "threadId": 1, "allThreadsStopped": True})
        elif command == "setFunctionBreakpoints":
            arguments = request.get("arguments", {})
            names = [item.get("name", "") for item in arguments.get("breakpoints", [])]
            response(request, body={
                "breakpoints": [{"verified": True, "line": 2} for _ in names]
            })
            event("output", {"category": "console",
                             "text": "function breakpoints %s %s\n" % (len(names), ",".join(names))})
        elif command == "setBreakpoints":
            arguments = request.get("arguments", {})
            source = arguments.get("source", {})
            lines = arguments.get("breakpoints", [])
            response(request, body={
                "breakpoints": [
                    {"verified": True, "line": item.get("line", 0)}
                    for item in lines
                ]
            })
            event("output", {"category": "console",
                             "text": "breakpoints %s %s\n" % (len(lines), source.get("path", ""))})
        elif command == "configurationDone":
            response(request)
            event("output", {"category": "console", "text": "configured\n"})
            # GDB prints breakpoint diagnostics on stdout even though they are debugger output;
            # the service must send this to the Debugger Console, not to the program page.
            event("output", {"category": "stdout",
                             "text": "No source file named /tmp/fake.cpp.\n"})
            event("output", {"category": "stdout", "text": "debuggee says hi\n"})
        elif command == "threads":
            response(request, body={
                "threads": [{"id": 1, "name": "main"}, {"id": 2, "name": "worker"}]
            })
        elif command == "stackTrace":
            thread_id = request.get("arguments", {}).get("threadId", 1)
            if thread_id == 2:
                frames = [
                    {"id": 200, "name": "worker", "line": 7, "column": 3,
                     "source": {"path": "/tmp/fake.cpp", "name": "fake.cpp"}},
                    {"id": 201, "name": "main", "line": 3, "column": 5,
                     "source": {"path": "/tmp/fake.cpp", "name": "fake.cpp"}},
                ]
            else:
                frames = [
                    {"id": 100, "name": "main", "line": 3, "column": 5,
                     "source": {"path": "/tmp/fake.cpp", "name": "fake.cpp"}}
                ]
            response(request, body={"stackFrames": frames})
        elif command == "scopes":
            response(request, body={
                "scopes": [
                    {"name": "Locals", "presentationHint": "locals", "variablesReference": 1000,
                     "expensive": False},
                    {"name": "Registers", "presentationHint": "registers", "variablesReference": 2000,
                     "expensive": False},
                    {"name": "Globals", "presentationHint": "globals", "variablesReference": 3000,
                     "expensive": False},
                ]
            })
        elif command == "variables":
            reference = request.get("arguments", {}).get("variablesReference", 0)
            if reference == 2000:
                variables = [
                    {"name": "rax", "value": "0x0", "type": "long", "variablesReference": 0},
                    {"name": "rip", "value": "0x401000", "type": "long", "variablesReference": 0},
                ]
            elif reference == 3000:
                variables = [
                    {"name": "globalValue", "value": "7", "type": "int", "variablesReference": 0}
                ]
            elif reference == 1001:
                variables = [
                    {"name": "member", "value": "42", "type": "int", "variablesReference": 0},
                    {"name": "nested", "value": "{...}", "type": "Fake", "variablesReference": 1006},
                ]
            elif reference == 1006:
                variables = [
                    {"name": "deep", "value": "7", "type": "int", "variablesReference": 0}
                ]
            elif reference == 1002:
                # GDB DAP exposes a reference through one synthetic child named "value".
                variables = [
                    {"name": "value", "value": "", "type": "Fake", "variablesReference": 1003}
                ]
            elif reference == 1003:
                variables = [
                    {"name": "member", "value": "42", "type": "int", "variablesReference": 0}
                ]
            elif reference == 1004:
                # GDB DAP also wraps a pointer's target in a single "value" child; the trailing
                # const qualifier must not stop the model from recognizing the pointer.
                variables = [
                    {"name": "value", "value": "", "type": "Fake", "variablesReference": 1005}
                ]
            elif reference == 1005:
                variables = [
                    {"name": "member", "value": "42", "type": "int", "variablesReference": 0}
                ]
            else:
                variables = [
                    {"name": "i", "value": "0", "type": "int", "variablesReference": 0},
                    {"name": "obj", "value": "{...}", "type": "Fake", "variablesReference": 1001},
                    {"name": "ref", "value": "@0x0", "type": "Fake &", "variablesReference": 1002},
                    {"name": "ptr", "value": "0x0", "type": "Fake * const", "variablesReference": 1004},
                ]
            response(request, body={"variables": variables})
        elif command in ("continue", "next", "stepIn", "stepOut", "pause"):
            response(request)
            if command == "continue":
                event("continued", {"threadId": 1, "allThreadsContinued": True})
            elif STOP_ON_STEP and command in ("next", "stepIn", "stepOut"):
                event("stopped", {"reason": "step", "threadId": 1, "allThreadsStopped": True})
            event("output", {"category": "console", "text": "run control %s\n" % command})
        elif command == "evaluate":
            expression = request.get("arguments", {}).get("expression", "")
            if "--echo-evaluate" in sys.argv:
                event("output", {"category": "console", "text": "evaluate %s\n" % expression})
            if "bad" in expression:
                response(request, success=False, message="evaluation failed")
            else:
                response(request, body={"result": "2", "type": "int", "variablesReference": 0})
        elif command == "disconnect":
            response(request)
            return 0
        else:
            response(request)


if __name__ == "__main__":
    sys.exit(main())
