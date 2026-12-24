#!/usr/bin/env node
/**
 * NovaUI — Accessible, Basecoat/shadcn-inspired Component Registry for NovaCPP
 * Zero React. Powered by Nova Signals (0ms client reactivity) + C++17 np::Component.
 *
 * Usage:
 *   npx create-novacpp add --list
 *   npx create-novacpp add dialog tabs toast dropdown table
 */

import fs from 'fs';
import path from 'path';

export const NOVAUI_COMPONENTS = {
    dialog: {
        filename: 'NovaDialog.hpp',
        description: 'Accessible modal dialog (0ms open/close, Escape key, backdrop dismiss)',
        code: `#pragma once
#include "novacpp/html.hpp"
#include <string>

class NovaDialog : public np::Component {
    std::string m_title;
    std::string m_description;
    std::string m_triggerLabel;
public:
    NovaDialog(std::string id = "nova-dialog",
               std::string title = "Confirm Action",
               std::string description = "This modal opens at 0ms using Nova Signals — zero server round-trip.",
               std::string triggerLabel = "Open Dialog")
        : Component(std::move(id)),
          m_title(std::move(title)),
          m_description(std::move(description)),
          m_triggerLabel(std::move(triggerLabel)) {}

    void render(np::RenderContext& np) override {
        np << R"html(<div nova-signals='{"open": false}'>
            <button type="button" class="btn-primary" nova-on-click="open = true">)html"
           << np::escapeHtml(m_triggerLabel)
           << R"html(</button>
            <div class="novaui-dialog-backdrop" nova-show="open" role="dialog" aria-modal="true" nova-on-click="open = false">
                <div class="novaui-dialog" onclick="event.stopPropagation()">
                    <div class="novaui-dialog-header">
                        <h3>)html" << np::escapeHtml(m_title) << R"html(</h3>
                        <button type="button" class="novaui-icon-btn" aria-label="Close" nova-on-click="open = false">&times;</button>
                    </div>
                    <p class="novaui-dialog-desc">)html" << np::escapeHtml(m_description) << R"html(</p>
                    <div class="novaui-dialog-footer">
                        <button type="button" class="btn-secondary" nova-on-click="open = false">Cancel</button>
                        <button type="button" class="btn-primary" nova-on-click="open = false">Continue</button>
                    </div>
                </div>
            </div>
        </div>)html";
    }
};
`
    },

    tabs: {
        filename: 'NovaTabs.hpp',
        description: 'Instant 0ms accessible tab panel switcher powered by nova-signals',
        code: `#pragma once
#include "novacpp/html.hpp"

class NovaTabs : public np::Component {
public:
    explicit NovaTabs(std::string id = "nova-tabs") : Component(std::move(id)) {}

    void render(np::RenderContext& np) override {
        np << R"html(<div class="bento-card col-12" nova-signals='{"tab": "overview"}'>
            <div class="novaui-tablist" role="tablist">
                <button type="button" role="tab" class="novaui-tab" nova-class="active:tab === 'overview'" nova-on-click="tab = 'overview'">Overview</button>
                <button type="button" role="tab" class="novaui-tab" nova-class="active:tab === 'analytics'" nova-on-click="tab = 'analytics'">Analytics</button>
                <button type="button" role="tab" class="novaui-tab" nova-class="active:tab === 'settings'" nova-on-click="tab = 'settings'">Settings</button>
            </div>
            <div class="novaui-tabpanel" role="tabpanel" nova-show="tab === 'overview'">
                <h4>Overview</h4>
                <p>Switches instantly at 0ms in the browser with zero server round-trip.</p>
            </div>
            <div class="novaui-tabpanel" role="tabpanel" nova-show="tab === 'analytics'">
                <h4>Analytics</h4>
                <p>Pair with <code>nova-click</code> or <code>nova-stream</code> for live C++ metrics.</p>
            </div>
            <div class="novaui-tabpanel" role="tabpanel" nova-show="tab === 'settings'">
                <h4>Settings</h4>
                <p>Configure workspace preferences with two-way <code>nova-bind</code>.</p>
            </div>
        </div>)html";
    }
};
`
    },

    toast: {
        filename: 'NovaToast.hpp',
        description: 'Dismissible notification toast powered by nova-signals',
        code: `#pragma once
#include "novacpp/html.hpp"
#include <string>

class NovaToast : public np::Component {
    std::string m_message;
public:
    NovaToast(std::string id = "nova-toast", std::string message = "Changes saved successfully.")
        : Component(std::move(id)), m_message(std::move(message)) {}

    void render(np::RenderContext& np) override {
        np << R"html(<div nova-signals='{"visible": false}'>
            <button type="button" class="btn-secondary" nova-on-click="visible = true">Show Toast</button>
            <div class="novaui-toast" role="status" aria-live="polite" nova-show="visible">
                <span>)html" << np::escapeHtml(m_message) << R"html(</span>
                <button type="button" class="novaui-icon-btn" aria-label="Dismiss" nova-on-click="visible = false">&times;</button>
            </div>
        </div>)html";
    }
};
`
    },

    dropdown: {
        filename: 'NovaDropdown.hpp',
        description: 'Accessible dropdown menu with 0ms client toggle',
        code: `#pragma once
#include "novacpp/html.hpp"

class NovaDropdown : public np::Component {
public:
    explicit NovaDropdown(std::string id = "nova-dropdown") : Component(std::move(id)) {}

    void render(np::RenderContext& np) override {
        np << R"html(<div class="novaui-dropdown" nova-signals='{"open": false}'>
            <button type="button" class="btn-secondary" aria-haspopup="menu" nova-on-click="open = !open">
                Actions &#9662;
            </button>
            <div class="novaui-dropdown-menu" role="menu" nova-show="open">
                <button type="button" role="menuitem" class="novaui-dropdown-item" nova-on-click="open = false">Edit Record</button>
                <button type="button" role="menuitem" class="novaui-dropdown-item" nova-on-click="open = false">Duplicate</button>
                <button type="button" role="menuitem" class="novaui-dropdown-item novaui-danger" nova-on-click="open = false">Delete</button>
            </div>
        </div>)html";
    }
};
`
    },

    table: {
        filename: 'NovaTable.hpp',
        description: 'Responsive styled data table component for SQL records',
        code: `#pragma once
#include "novacpp/html.hpp"
#include <map>
#include <string>
#include <vector>

class NovaTable : public np::Component {
    std::vector<std::string> m_columns;
    std::vector<std::map<std::string, std::string>> m_rows;
public:
    NovaTable(std::string id = "nova-table",
              std::vector<std::string> columns = {"id", "name", "role"})
        : Component(std::move(id)), m_columns(std::move(columns)) {}

    void setRows(std::vector<std::map<std::string, std::string>> rows) {
        m_rows = std::move(rows);
    }

    void render(np::RenderContext& np) override {
        np << "<div class='bento-card col-12'><div class='novaui-table-wrap'><table class='novaui-table'><thead><tr>";
        for (const auto& col : m_columns) {
            np << "<th>" << np::escapeHtml(col) << "</th>";
        }
        np << "</tr></thead><tbody>";
        for (const auto& row : m_rows) {
            np << "<tr>";
            for (const auto& col : m_columns) {
                auto it = row.find(col);
                np << "<td>" << np::escapeHtml(it != row.end() ? it->second : "") << "</td>";
            }
            np << "</tr>";
        }
        np << "</tbody></table></div></div>";
    }
};
`
    }
};

export function runAddCommand(args, targetDir = process.cwd()) {
    if (args.length === 0 || args.includes('--list') || args.includes('-l') || args.includes('--help')) {
        console.log('\nNovaUI Component Registry (Zero-React, 0ms Nova Signals)\n');
        console.log('Usage: npx create-novacpp add <component...>\n');
        console.log('Available components:');
        for (const [name, meta] of Object.entries(NOVAUI_COMPONENTS)) {
            console.log(`  - ${name.padEnd(12)} ${meta.description}`);
        }
        console.log();
        return;
    }

    const compDir = path.join(targetDir, 'src', 'components');
    fs.mkdirSync(compDir, { recursive: true });

    let added = 0;
    for (const raw of args) {
        const name = raw.toLowerCase().trim();
        const entry = NOVAUI_COMPONENTS[name];
        if (!entry) {
            console.error(`[NovaUI] Unknown component '${name}'. Run 'npx create-novacpp add --list' to see available components.`);
            continue;
        }
        const outPath = path.join(compDir, entry.filename);
        fs.writeFileSync(outPath, entry.code, 'utf-8');
        console.log(`  + Added src/components/${entry.filename} (${name})`);
        added++;
    }

    if (added > 0) {
        console.log(`\n[NovaUI] Installed ${added} component(s). Include with #include "components/<File>.hpp".\n`);
    }
}


// Allow direct CLI invocation from nova.bat / nova.sh
import { fileURLToPath } from 'url';
if (process.argv[1] === fileURLToPath(import.meta.url)) {
    runAddCommand(process.argv.slice(2), process.cwd());
}
