#!/usr/bin/env node
/**
 * NovaCPP Hot Reloading & Fast Refresh Watch Runner
 * Watches source files, triggers incremental C++ builds or instant CSS injection,
 * and maintains continuous SSE communication with the browser.
 */

import fs from 'fs';
import os from 'os';
import path from 'path';
import http from 'http';
import net from 'net';
import { spawn, execSync } from 'child_process';
import { fileURLToPath } from 'url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const ROOT_DIR = path.resolve(__dirname, '..');
const PORT = Number(process.env.PORT || 8080);
const CPU_JOBS = Math.max(2, os.cpus().length);

let serverProcess = null;
let isRebuilding = false;
let pendingFile = null;
const debounceTimers = new Map();

// ANSI Colors
const CYAN = '\x1b[36m';
const GREEN = '\x1b[32m';
const YELLOW = '\x1b[33m';
const RED = '\x1b[31m';
const RESET = '\x1b[0m';
const BOLD = '\x1b[1m';

function log(prefix, msg, color = CYAN) {
    console.log(`${color}${BOLD}[${prefix}]${RESET} ${msg}`);
}

function getBinaryPath() {
    const isWindows = process.platform === 'win32';
    const exeName = isWindows ? 'NovaCPP.exe' : 'NovaCPP';
    const candidates = [
        path.join(ROOT_DIR, 'build', 'Debug', exeName),
        path.join(ROOT_DIR, 'build', exeName),
        path.join(ROOT_DIR, 'build', 'Release', exeName),
    ];
    for (const p of candidates) {
        if (fs.existsSync(p)) return p;
    }
    return candidates[0];
}

// Check if TCP port is free
function isPortFree(port = PORT) {
    return new Promise((resolve) => {
        const srv = net.createServer();
        srv.once('error', () => resolve(false));
        srv.once('listening', () => {
            srv.close(() => resolve(true));
        });
        srv.listen(port, '127.0.0.1');
    });
}

async function waitForPortFree(port = PORT, maxWaitMs = 3000) {
    const start = Date.now();
    while (Date.now() - start < maxWaitMs) {
        if (await isPortFree(port)) return true;
        await new Promise((r) => setTimeout(r, 80));
    }
    return false;
}

// Scoped process termination: kills only the server process tree spawned by this runner
function killCurrentServer() {
    if (!serverProcess || !serverProcess.pid) return;
    const pid = serverProcess.pid;
    serverProcess = null;
    try {
        if (process.platform === 'win32') {
            execSync(`taskkill /F /T /PID ${pid} 2>nul`, { stdio: 'ignore' });
        } else {
            try {
                process.kill(-pid, 'SIGKILL');
            } catch (e) {
                process.kill(pid, 'SIGKILL');
            }
        }
    } catch (e) {}
}

// Stop any server instance listening specifically on our target PORT
function stopServerOnPort(port = PORT) {
    return new Promise((resolve) => {
        const req = http.request({
            hostname: '127.0.0.1',
            port: port,
            path: '/nova/stop',
            method: 'POST',
            timeout: 500
        }, () => {
            setTimeout(resolve, 250);
        });
        req.on('error', () => resolve(true));
        req.on('timeout', () => { req.destroy(); resolve(true); });
        req.end();
    });
}

// Send HMR event to the running NovaCPP server
function broadcastHMREvent(event, data = {}) {
    return new Promise((resolve) => {
        const payload = JSON.stringify(data);
        const req = http.request({
            hostname: '127.0.0.1',
            port: PORT,
            path: '/nova/hmr/broadcast',
            method: 'POST',
            headers: {
                'Content-Type': 'application/json',
                'X-Nova-HMR-Event': event,
                'Content-Length': Buffer.byteLength(payload)
            },
            timeout: 1000
        }, (res) => {
            res.resume();
            resolve(res.statusCode === 200);
        });

        req.on('error', () => resolve(false));
        req.on('timeout', () => { req.destroy(); resolve(false); });
        req.write(payload);
        req.end();
    });
}

// Gracefully stop server and ensure port + Windows binary file locks are released
async function stopServer() {
    if (serverProcess) {
        await stopServerOnPort(PORT);
        killCurrentServer();
    } else {
        await stopServerOnPort(PORT);
    }
    await waitForPortFree(PORT, 3000);
    // Small Windows handle-release margin so MSVC LINK.exe never hits LNK1168
    if (process.platform === 'win32') {
        await new Promise((r) => setTimeout(r, 150));
    }
}

// Poll server until it is fully listening and responding
function waitForServerReady(port = PORT, maxWaitMs = 8000) {
    const start = Date.now();
    return new Promise((resolve) => {
        const check = () => {
            const req = http.request({
                hostname: '127.0.0.1',
                port: port,
                path: '/healthz',
                method: 'GET',
                timeout: 300
            }, (res) => {
                res.resume();
                if (res.statusCode >= 200 && res.statusCode < 500) {
                    resolve(true);
                } else {
                    retry();
                }
            });
            req.on('error', retry);
            req.on('timeout', () => { req.destroy(); retry(); });
            req.end();
        };

        const retry = () => {
            if (Date.now() - start > maxWaitMs) {
                resolve(false);
            } else {
                setTimeout(check, 80);
            }
        };

        check();
    });
}

// Execute incremental C++ build asynchronously so the watcher stays responsive
function runBuild() {
    log('BUILD', 'Compiling changes...', CYAN);
    const start = Date.now();
    const args = ['--build', 'build', '--target', 'NovaCPP', '--parallel', String(CPU_JOBS)];
    if (process.platform === 'win32') {
        args.push('--config', 'Debug');
    }

    return new Promise((resolve) => {
        let output = '';
        const child = spawn('cmake', args, { cwd: ROOT_DIR, stdio: ['ignore', 'pipe', 'pipe'] });
        child.stdout.on('data', (d) => { output += d.toString(); });
        child.stderr.on('data', (d) => { output += d.toString(); });
        child.on('error', (err) => {
            log('BUILD', `Failed to invoke cmake: ${err.message}`, RED);
            resolve({ success: false, error: err.message });
        });
        child.on('close', (code) => {
            const elapsed = ((Date.now() - start) / 1000).toFixed(2);
            if (code === 0) {
                log('BUILD', `Compilation succeeded in ${elapsed}s`, GREEN);
                resolve({ success: true, error: null });
            } else {
                log('BUILD', `Compilation failed (${elapsed}s). See compiler output below.`, RED);
                if (output.trim()) {
                    console.error(output.trim());
                }
                resolve({ success: false, error: output.trim() || `cmake exited with code ${code}` });
            }
        });
    });
}

// Spawn NovaCPP server binary
function startServer() {
    const binaryPath = getBinaryPath();
    if (!fs.existsSync(binaryPath)) {
        log('ERROR', `Binary not found at ${binaryPath}.`, RED);
        return false;
    }

    log('SERVER', `Launching ${path.basename(binaryPath)} on http://localhost:${PORT}`, GREEN);

    serverProcess = spawn(binaryPath, [], {
        cwd: ROOT_DIR,
        env: { ...process.env, NOVA_DEV: '1' },
        stdio: ['ignore', 'inherit', 'inherit']
    });

    serverProcess.on('exit', (code) => {
        if (!isRebuilding && code !== null && code !== 0) {
            log('SERVER', `Process exited with code ${code}`, YELLOW);
        }
    });
    return true;
}

function shouldIgnorePath(filepath) {
    const rel = path.relative(ROOT_DIR, filepath);
    if (!rel || rel.startsWith('..')) return true;
    const segments = rel.split(path.sep);
    return segments.some((s) => s === 'build' || s === '.git' || s === '.vscode' || s === 'node_modules' || s === 'dist');
}

// Handle file change events
async function handleFileChange(filepath) {
    if (shouldIgnorePath(filepath)) return;

    const ext = path.extname(filepath).toLowerCase();
    const basename = path.basename(filepath);

    // 0. npm package dependencies changed
    if (basename === 'package.json') {
        log('VENDOR', 'package.json changed -> Re-bundling vendor modules...', CYAN);
        try {
            execSync('node scripts/bundle-vendor.js', { cwd: ROOT_DIR, stdio: 'inherit' });
            await broadcastHMREvent('reload', { file: basename, timestamp: Date.now() });
        } catch (e) {
            log('VENDOR', 'Vendor bundle error: ' + e.message, RED);
        }
        return;
    }

    // 1. Instant CSS Hot Swap (Zero compilation, <15ms)
    if (ext === '.css') {
        log('HMR', `CSS changed (${basename}) -> Pushing hot stylesheet swap...`, GREEN);
        await broadcastHMREvent('style-update', { file: basename, timestamp: Date.now() });
        return;
    }

    // 2. Client JS changed
    const rel = path.relative(ROOT_DIR, filepath);
    if (ext === '.js' && rel.startsWith('render' + path.sep)) {
        log('HMR', `Client script changed (${basename}) -> Pushing live reload...`, YELLOW);
        await broadcastHMREvent('reload', { file: basename, timestamp: Date.now() });
        return;
    }

    // 2b. .nova Single-File Component changed -> transpile with native C++17 nova_compiler
    if (ext === '.nova') {
        log('NOVA-SFC', `Component changed (${basename}) -> Transpiling .nova with native C++17 nova_compiler...`, CYAN);
        try {
            const isWin = process.platform === 'win32';
            const exe = isWin ? 'nova_compiler.exe' : 'nova_compiler';
            const compilerBin = [
                path.join(ROOT_DIR, 'build', 'Debug', exe),
                path.join(ROOT_DIR, 'build', 'Release', exe),
                path.join(ROOT_DIR, 'build', exe)
            ].find(p => fs.existsSync(p));
            if (compilerBin) {
                execSync(`"${compilerBin}" src build/generated render/dist/scoped.css`, { cwd: ROOT_DIR, stdio: 'inherit' });
            }
        } catch (e) {
            log('NOVA-SFC', 'Transpile error: ' + e.message, RED);
            await broadcastHMREvent('build-error', { error: e.message });
            return;
        }
    }

    // 3. C++ Source, .nova SFC, or CMakeLists.txt changed (Incremental compile + Component Fast Refresh)
    if (ext === '.cpp' || ext === '.hpp' || ext === '.h' || ext === '.nova' || basename === 'CMakeLists.txt') {
        if (isRebuilding) {
            pendingFile = filepath;
            return;
        }

        isRebuilding = true;
        log('FAST REFRESH', `Source changed (${basename}) -> Hot recompiling...`, CYAN);

        await stopServer();
        const buildResult = await runBuild();

        isRebuilding = false;

        if (buildResult.success) {
            if (startServer()) {
                const ready = await waitForServerReady(PORT, 8000);
                if (ready) {
                    log('HMR', 'Fast Refresh ready. Broadcasting reload event...', GREEN);
                    await broadcastHMREvent('build-success');
                    await broadcastHMREvent('reload', { file: basename, timestamp: Date.now() });
                } else {
                    log('SERVER', 'Server started but did not respond within timeout.', YELLOW);
                }
            }
        } else {
            log('HMR', 'Build failed. Relaunching previous binary to display error overlay...', YELLOW);
            if (startServer()) {
                const ready = await waitForServerReady(PORT, 5000);
                if (ready) {
                    await broadcastHMREvent('build-error', { error: buildResult.error });
                }
            }
        }

        if (pendingFile) {
            const next = pendingFile;
            pendingFile = null;
            handleFileChange(next);
        }
    }
}

// Watch directory recursively with per-file debouncing (simultaneous CSS + C++ saves never collide)
function scheduleFileChange(fullPath) {
    const prev = debounceTimers.get(fullPath);
    if (prev) clearTimeout(prev);
    debounceTimers.set(fullPath, setTimeout(() => {
        debounceTimers.delete(fullPath);
        handleFileChange(fullPath);
    }, 120));
}

function watchDirectory(dir) {
    if (!fs.existsSync(dir)) return;

    fs.watch(dir, { recursive: true }, (eventType, filename) => {
        if (!filename) return;
        scheduleFileChange(path.join(dir, filename));
    });
}

// Main execution
console.log(`\n${CYAN}${BOLD}========================================${RESET}`);
console.log(`${CYAN}${BOLD}   NovaCPP Hot Reloading Dev Runner   ${RESET}`);
console.log(`${CYAN}${BOLD}========================================${RESET}\n`);

// Clean up any stale process listening on this port before starting
await stopServerOnPort(PORT);
await waitForPortFree(PORT, 3000);

// Ensure build directory exists
if (!fs.existsSync(path.join(ROOT_DIR, 'build', 'CMakeCache.txt'))) {
    log('INIT', 'Running initial CMake configuration...', CYAN);
    execSync('cmake -B build', { cwd: ROOT_DIR, stdio: 'inherit' });
}

// Pre-bundle any declared vendor packages before starting server
try {
    execSync('node scripts/bundle-vendor.js', { cwd: ROOT_DIR, stdio: 'inherit' });
} catch (e) {}

// Start initial build & server
const initBuild = await runBuild();
if (initBuild.success) {
    startServer();
    await waitForServerReady(PORT, 8000);
} else {
    log('INIT', 'Initial build failed. Fix errors and save a file to trigger Fast Refresh.', RED);
}

// Watch src, render, novacpp folders and package.json
log('WATCH', 'Watching for changes in src/, render/, novacpp/, and package.json...', CYAN);
watchDirectory(path.join(ROOT_DIR, 'src'));
watchDirectory(path.join(ROOT_DIR, 'render'));
watchDirectory(path.join(ROOT_DIR, 'novacpp'));

const rootPkg = path.join(ROOT_DIR, 'package.json');
if (fs.existsSync(rootPkg)) {
    fs.watch(rootPkg, () => {
        scheduleFileChange(rootPkg);
    });
}

const cmakeFile = path.join(ROOT_DIR, 'CMakeLists.txt');
if (fs.existsSync(cmakeFile)) {
    fs.watch(cmakeFile, () => {
        scheduleFileChange(cmakeFile);
    });
}

// Clean shutdown on Ctrl+C / SIGTERM
async function shutdown() {
    log('WATCH', 'Shutting down dev server...', YELLOW);
    await stopServer();
    process.exit(0);
}
process.on('SIGINT', shutdown);
process.on('SIGTERM', shutdown);
