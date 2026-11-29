// SPDX-License-Identifier: GPL-3.0-only
// After building all three experimental packages, exercise their real loaders on simulated NOR.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { main } from "../tools/flash.mjs";
import { simAccess } from "./simpedal.mjs";

const tmp = mkdtempSync(join(tmpdir(), "pitsch-rollback-"));
const timing = { afterUpgrade: 50, afterStep1: 50, loaderWait: 5000, step1Idle: 3000, step2Idle: 5000,
  afterWrite: 50, backWait: 5000, perRequest: 0, poll: 50 };
try {
  execFileSync("python3", ["tests/fixtures.py", tmp]);
  let input = join(tmp, "flash_old.bin");
  const initial = readFileSync(input);
  const user = [[0xc0000, 0xe0000], [0xee000, 0xfc000]];
  for (const [lo, hi] of user) for (let i = lo; i < hi; i++) initial[i] = (i * 7) & 255;
  writeFileSync(input, initial);
  let reference;
  const stable = "docs/firmware";
  for (const [dir, ver] of [[stable, 963], ["build/low-latency", 964], ["build/low-latency-diag", 965],
                            ["build/latency-reference", 966], [stable, 963]]) {
    const output = join(tmp, reference ? "after-" + ver : "original");
    const product = "BlackBox_" + ver;
    const args = [input, "--dump", output];
    if (!reference) args.push("--stock", "BlackBox_021");
    const sim = simAccess(args);
    try {
      await sim.ready;
      const code = await main(["--confirm-flash", "--manifest", resolve(dir, "manifest.json"),
        "--package", resolve(dir, product + ".fwsc")], { access: sim.access, timing, say: () => {} });
      assert.equal(code, 0, "simulated OTA " + product);
      assert(sim.log.includes("app " + product), "identity of written app " + product);
    } finally { await sim.end(); }
    const bytes = readFileSync(output);
    for (const [lo, hi] of user) assert(bytes.subarray(lo, hi).equals(initial.subarray(lo, hi)), "user flash changed");
    const app = bytes.subarray(0x4000, 0xa3000);
    if (!reference) reference = app;
    else if (ver === 963) assert(app.equals(reference), "rollback app differs");
    console.log(product + " verified, simulated user flash intact");
    input = output;
  }
} finally { rmSync(tmp, { recursive: true, force: true }); }
