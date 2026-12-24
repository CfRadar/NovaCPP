#!/usr/bin/env node

import fs from "fs-extra";
import path from "path";
import { fileURLToPath } from "url";
import { execSync } from "child_process";
import chalk from "chalk";
import ora from "ora";
import { runAgentCommand } from "../NovaCPP/scripts/agent-cli.js";
import { runAddCommand } from "../NovaCPP/scripts/novaui-registry.js";

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);

// Parse CLI arguments
const rawArgs = process.argv.slice(2);

// Handle 'agent' subcommands directly
if (rawArgs[0] === "agent") {
    await runAgentCommand(rawArgs.slice(1), process.cwd());
    process.exit(0);
}

// Handle 'add' subcommand for NovaUI components (like shadcn add)
if (rawArgs[0] === "add") {
    runAddCommand(rawArgs.slice(1), process.cwd());
    process.exit(0);
}

if (rawArgs.includes("-h") || rawArgs.includes("--help") || rawArgs.length === 0) {
    console.log(chalk.bold("\nNovaCPP Application Scaffolder"));
    console.log("Usage:");
    console.log("  npx create-novacpp <project-name> [options]\n");
    console.log("Options:");
    console.log("  -h, --help               Display help information\n");
    console.log("Agent Management Commands:");
    console.log("  npx create-novacpp agent install [--agent <name>|all] [--global]");
    console.log("  npx create-novacpp agent list");
    console.log("  npx create-novacpp agent doctor");
    console.log("  npx create-novacpp agent update\n");
    console.log("Examples:");
    console.log("  npx create-novacpp my-app\n");
    if (rawArgs.length === 0) {
        console.log(chalk.red("Error: Please provide a project name.\n"));
        process.exit(1);
    }
    process.exit(0);
}

const projectName = rawArgs.find(arg => !arg.startsWith("-"));

if (!projectName) {
    console.log(chalk.red("Please provide a valid project name."));
    process.exit(1);
}

// Determine template selection
let isMinimal = rawArgs.includes("--minimal") || rawArgs.includes("-m") || rawArgs.includes("--template=minimal");
const templateArgIdx = rawArgs.indexOf("--template");
if (templateArgIdx !== -1 && rawArgs[templateArgIdx + 1]) {
    if (rawArgs[templateArgIdx + 1].toLowerCase() === "minimal") {
        isMinimal = true;
    }
}

// Pre-flight diagnostic check for CMake and C++ compiler
function checkSystemPrerequisites() {
    const checks = {
        cmake: false,
        compiler: false
    };

    try {
        execSync("cmake --version", { stdio: "ignore" });
        checks.cmake = true;
    } catch (e) {}

    try {
        if (process.platform === "win32") {
            execSync("where cl.exe 2>nul || where clang 2>nul || where g++ 2>nul", { stdio: "ignore" });
        } else {
            execSync("which g++ 2>/dev/null || which clang++ 2>/dev/null", { stdio: "ignore" });
        }
        checks.compiler = true;
    } catch (e) {}

    if (!checks.cmake || !checks.compiler) {
        console.log(chalk.yellow("\n[NovaCPP Diagnostic Notice]"));
        if (!checks.cmake) {
            console.log(chalk.yellow("  - CMake was not detected in PATH."));
            console.log(chalk.gray("    Install via: winget install Kitware.CMake (Windows) or brew install cmake (macOS)"));
        }
        if (!checks.compiler) {
            console.log(chalk.yellow("  - C++17 compiler (MSVC/GCC/Clang) was not detected."));
            console.log(chalk.gray("    Install 'Desktop development with C++' in Visual Studio Installer (Windows) or build-essential (Linux)"));
        }
        console.log();
    }
}

checkSystemPrerequisites();

const source = path.join(__dirname, "../NovaCPP");
const destination = path.join(process.cwd(), projectName);

if (await fs.pathExists(destination)) {
    console.log(chalk.red(`Folder '${projectName}' already exists.`));
    process.exit(1);
}

const templateLabel = "Modular Starter";
const spinner = ora(`Creating NovaCPP project (${templateLabel})...`).start();

await fs.copy(source, destination, {
    filter: (src) => {
        const relative = path.relative(source, src);
        if (!relative) return true; // root folder
        const segments = relative.split(path.sep);
        const forbidden = ["build", ".git", ".vscode", "node_modules", "dist", "cli"];
        return !segments.some(seg => forbidden.includes(seg));
    }
});

// Initialize .env from .env.example if not present
const envExamplePath = path.join(destination, ".env.example");
const envPath = path.join(destination, ".env");
if (await fs.pathExists(envExamplePath) && !(await fs.pathExists(envPath))) {
    await fs.copy(envExamplePath, envPath);
}

// Ensure data directory exists for embedded SQLite storage
await fs.ensureDir(path.join(destination, "data"));

// Ensure executable permissions on POSIX runner script
const novaShPath = path.join(destination, "nova.sh");
if (await fs.pathExists(novaShPath)) {
    try {
        await fs.chmod(novaShPath, 0o755);
    } catch (e) {}
}

spinner.text = "Installing dependencies...";

execSync("npm install", {
    cwd: destination,
    stdio: "ignore"
});

// Configure full agent AI skills suite (Antigravity, Claude, Cursor, Copilot, Windsurf)
try {
    await runAgentCommand(["install", "--agent", "all"], destination);
} catch (e) {}

spinner.succeed(`NovaCPP project created successfully! (${templateLabel})`);

console.log();
console.log(chalk.green(`cd ${projectName}`));
console.log(chalk.cyan("To start development:"));
console.log(chalk.green("  npm run dev"));
console.log(chalk.cyan("Or run directly with the native runner:"));
if (process.platform === "win32") {
    console.log(chalk.green("  nova.bat run"));
} else {
    console.log(chalk.green("  ./nova.sh run"));
}
