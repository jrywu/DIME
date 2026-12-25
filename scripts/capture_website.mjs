// Purpose: take full-page pictures of the DIME website without a window on the desktop.
// Use:     node scripts/capture_website.mjs [page.html] [output folder] [selector] [suffix]
//          The defaults are docs/website/index.html and txt/website-preview.
//          The script removes the elements of the selector before it takes the pictures.
//          Example, the first view without a picture:
//          node scripts/capture_website.mjs docs/website/index.html txt/website-preview .shot -no-picture
// Needs:   Node 22 or later, and the headless Chromium of Playwright
//          (set HEADLESS_SHELL to use another chrome-headless-shell.exe).
// The script also reports horizontal overflow, page errors, and each request that is not a local file.
import { spawn } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { basename, join, resolve } from "node:path";
import { pathToFileURL } from "node:url";

const page = resolve(process.argv[2] ?? "docs/website/index.html");
const outDir = resolve(process.argv[3] ?? "txt/website-preview");
const removed = process.argv[4] ?? "";
const suffix = process.argv[5] ?? "";
const sizes = [{ width: 1440, height: 900 }, { width: 390, height: 844 }];
const themes = ["light", "dark"];

function findShell() {
  if (process.env.HEADLESS_SHELL) return process.env.HEADLESS_SHELL;
  const root = join(process.env.LOCALAPPDATA ?? "", "ms-playwright");
  const versions = existsSync(root)
    ? readdirSync(root).filter((name) => name.startsWith("chromium_headless_shell-")).sort().reverse()
    : [];
  for (const version of versions) {
    for (const folder of ["chrome-headless-shell-win64", "chrome-win"]) {
      for (const exe of ["chrome-headless-shell.exe", "headless_shell.exe"]) {
        const path = join(root, version, folder, exe);
        if (existsSync(path)) return path;
      }
    }
  }
  throw new Error("No chrome-headless-shell.exe was found. Set HEADLESS_SHELL.");
}

const profile = mkdtempSync(join(tmpdir(), "dime-website-"));
const browser = spawn(findShell(), ["--remote-debugging-port=0", `--user-data-dir=${profile}`, "about:blank"],
  { windowsHide: true, stdio: ["ignore", "ignore", "pipe"] });
const stopped = new Promise((done) => browser.on("exit", done));
const pause = (time) => new Promise((done) => setTimeout(done, time));

try {
  const endpoint = await new Promise((done, fail) => {
    let text = "";
    browser.stderr.on("data", (data) => {
      text += data;
      const match = text.match(/DevTools listening on (ws:\S+)/);
      if (match) done(match[1]);
    });
    browser.on("exit", () => fail(new Error("The browser stopped: " + text)));
  });

  const socket = new WebSocket(endpoint);
  await new Promise((done, fail) => { socket.onopen = done; socket.onerror = fail; });
  const waiting = new Map();
  const listeners = new Set();
  let lastId = 0;
  socket.onmessage = ({ data }) => {
    const message = JSON.parse(data);
    if (message.id) {
      const { done, fail } = waiting.get(message.id);
      waiting.delete(message.id);
      message.error ? fail(new Error(message.error.message)) : done(message.result);
    } else {
      listeners.forEach((listener) => listener(message));
    }
  };
  const send = (method, params = {}, sessionId) => new Promise((done, fail) => {
    const id = ++lastId;
    waiting.set(id, { done, fail });
    socket.send(JSON.stringify({ id, method, params, sessionId }));
  });

  mkdirSync(outDir, { recursive: true });
  for (const size of sizes) {
    for (const theme of themes) {
      const { targetId } = await send("Target.createTarget", { url: "about:blank" });
      const { sessionId } = await send("Target.attachToTarget", { targetId, flatten: true });
      const call = (method, params) => send(method, params, sessionId);
      const problems = [];
      let loaded;
      const load = new Promise((done) => { loaded = done; });
      const listener = (message) => {
        if (message.sessionId !== sessionId) return;
        const { method, params } = message;
        if (method === "Page.loadEventFired") loaded();
        if (method === "Network.requestWillBeSent" && !/^(file|data):/.test(params.request.url)) {
          problems.push("request to a server: " + params.request.url);
        }
        if (method === "Network.loadingFailed") problems.push("failed to load: " + params.errorText);
        if (method === "Runtime.exceptionThrown") problems.push("error: " + params.exceptionDetails.text);
      };
      listeners.add(listener);
      await call("Page.enable");
      await call("Network.enable");
      await call("Runtime.enable");
      await call("Emulation.setDeviceMetricsOverride",
        { ...size, deviceScaleFactor: size.width < 600 ? 2 : 1, mobile: size.width < 600 });
      await call("Emulation.setEmulatedMedia", { features: [{ name: "prefers-color-scheme", value: theme }] });
      await call("Page.navigate", { url: pathToFileURL(page).href });
      await load;
      if (removed) {
        await call("Runtime.evaluate", {
          expression: `document.querySelectorAll(${JSON.stringify(removed)}).forEach((item) => item.remove())`,
        });
      }
      // On a phone, innerWidth grows with content that is too wide. Compare with the set width.
      const { result } = await call("Runtime.evaluate", {
        awaitPromise: true, returnByValue: true,
        expression: `document.fonts.ready.then(() => ({
          height: document.documentElement.scrollHeight,
          wide: [...document.querySelectorAll("body *")]
            .filter((item) => item.getBoundingClientRect().right > ${size.width + 1})
            .map((item) => item.tagName + "." + item.className).slice(0, 5),
          overflow: document.documentElement.scrollWidth - ${size.width} }))`,
      });
      const { height, overflow, wide } = result.value;
      if (overflow > 0) problems.push(`horizontal overflow of ${overflow} px: ${wide.join(", ")}`);
      const { data } = await call("Page.captureScreenshot", {
        captureBeyondViewport: true, clip: { x: 0, y: 0, width: size.width, height, scale: 1 },
      });
      const file = join(outDir, `${basename(page, ".html")}${suffix}-${size.width}-${theme}.png`);
      writeFileSync(file, Buffer.from(data, "base64"));
      console.log(`${file} (${size.width} x ${height})`);
      problems.forEach((problem) => console.log("  " + problem));
      listeners.delete(listener);
      await send("Target.closeTarget", { targetId });
    }
  }
  // The browser can stop before it answers, so the script waits for its end and not for the answer.
  send("Browser.close").catch(() => {});
  await Promise.race([stopped, pause(5000)]);
} finally {
  browser.kill();
  await Promise.race([stopped, pause(5000)]);
  // The child processes of the browser can hold the profile for some seconds more.
  for (let attempt = 1; existsSync(profile); ++attempt) {
    try {
      rmSync(profile, { recursive: true, force: true });
    } catch (error) {
      if (attempt === 40) {
        console.log(`Delete this folder yourself: ${profile} (${error.code})`);
        break;
      }
      await pause(250);
    }
  }
}
process.exit();
