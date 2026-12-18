#pragma once

#include <string>
#include <stdexcept>
#include <sstream>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <mutex>

namespace np {

// Detailed payload capturing Human-in-the-Loop review context and UI directives
struct InterruptPayload {
    std::string threadId;
    std::string message;
    std::string actionRequired = "approve";
    std::string nodeId;
    std::string dataJson = "{}";
    double amount = 0.0;
    bool resumeSameNode = false;

    InterruptPayload() = default;

    InterruptPayload(std::string msg, std::string action = "approve", std::string node = "", bool reRun = false)
        : message(std::move(msg)), actionRequired(std::move(action)), nodeId(std::move(node)), resumeSameNode(reRun) {}
};

// Exception thrown when an active graph execution pauses for human input or permission
class GraphInterruptException : public std::exception {
private:
    InterruptPayload m_payload;
    std::string m_whatMsg;

public:
    std::string nodeName;

    explicit GraphInterruptException(InterruptPayload payload)
        : m_payload(std::move(payload)) {
        nodeName = m_payload.nodeId;
        m_whatMsg = "Graph execution interrupted at node '" + m_payload.nodeId +
                    "': " + m_payload.message + " (Action: " + m_payload.actionRequired + ")";
    }

    const InterruptPayload& payload() const noexcept {
        return m_payload;
    }

    InterruptPayload& payload() noexcept {
        return m_payload;
    }

    const char* what() const noexcept override {
        return m_whatMsg.c_str();
    }
};

// Explicit programmatic interruption invoked from within any node function
inline void interrupt(InterruptPayload payload) {
    throw GraphInterruptException(std::move(payload));
}

inline void interrupt(const std::string& message, const std::string& actionRequired = "approve", bool resumeSameNode = false) {
    InterruptPayload p;
    p.message = message;
    p.actionRequired = actionRequired;
    p.resumeSameNode = resumeSameNode;
    throw GraphInterruptException(std::move(p));
}

// Monolithic UI Component Generator for Human-in-the-Loop
class HITLUI {
public:
    // Generate a responsive Bento-style approval card with nova-form binding
    static std::string escapeHtml(const std::string& input) {
        std::string out;
        out.reserve(input.size() + 16);
        for (char c : input) {
            switch (c) {
                case '&': out += "&amp;"; break;
                case '<': out += "&lt;"; break;
                case '>': out += "&gt;"; break;
                case '"': out += "&quot;"; break;
                case '\'': out += "&#39;"; break;
                default: out += c; break;
            }
        }
        return out;
    }

    static std::string extractFormName(const std::string& formAction) {
        const std::string prefix = "/nova/form/";
        if (formAction.rfind(prefix, 0) == 0) {
            return formAction.substr(prefix.size());
        }
        return formAction;
    }

    static std::string renderApprovalCard(
        const InterruptPayload& payload,
        const std::string& formAction = "/nova/form/approve_action",
        const std::string& containerId = "approval-card"
    ) {
        std::string formName = escapeHtml(extractFormName(formAction));
        std::ostringstream ss;
        ss << "<div class='bento-card col-6' id='" << escapeHtml(containerId) << "'>\n"
           << "  <div class='card-header'>\n"
           << "    <span class='badge badge-warning'>Human Review Required</span>\n"
           << "    <h3>" << (payload.nodeId.empty() ? "Pending Decision" : escapeHtml(payload.nodeId)) << "</h3>\n"
           << "  </div>\n"
           << "  <div class='card-body'>\n"
           << "    <p class='interrupt-message'>" << escapeHtml(payload.message) << "</p>\n";
        
        if (payload.amount > 0.0) {
            ss << "    <div class='amount-highlight'>Amount: $" << payload.amount << "</div>\n";
        }

        ss << "  </div>\n"
           << "  <div class='card-footer'>\n"
           << "    <form nova-form='" << formName << "' action='" << escapeHtml(formAction) << "' method='POST'>\n"
           << "      <input type='hidden' name='thread_id' value='" << escapeHtml(payload.threadId) << "' />\n"
           << "      <input type='hidden' name='node_id' value='" << escapeHtml(payload.nodeId) << "' />\n"
           << "      <input type='hidden' name='action' value='" << escapeHtml(payload.actionRequired) << "' />\n"
           << "      <button type='submit' name='decision' value='approved' class='btn btn-primary'>Approve &amp; Resume</button>\n"
           << "      <button type='submit' name='decision' value='rejected' class='btn btn-secondary'>Reject</button>\n"
           << "    </form>\n"
           << "  </div>\n"
           << "</div>\n";
        return ss.str();
    }

    // Generate a textual prompt card requiring user input (e.g. clarification)
    static std::string renderInputPrompt(
        const InterruptPayload& payload,
        const std::string& inputName = "user_input",
        const std::string& placeholder = "Enter your feedback or clarification...",
        const std::string& formAction = "/nova/form/submit_input",
        const std::string& containerId = "input-prompt-card"
    ) {
        std::string formName = escapeHtml(extractFormName(formAction));
        std::ostringstream ss;
        ss << "<div class='bento-card col-6' id='" << escapeHtml(containerId) << "'>\n"
           << "  <div class='card-header'>\n"
           << "    <span class='badge badge-info'>Action Required</span>\n"
           << "    <h3>" << (payload.nodeId.empty() ? "User Input Required" : escapeHtml(payload.nodeId)) << "</h3>\n"
           << "  </div>\n"
           << "  <div class='card-body'>\n"
           << "    <p class='interrupt-message'>" << escapeHtml(payload.message) << "</p>\n"
           << "    <form nova-form='" << formName << "' action='" << escapeHtml(formAction) << "' method='POST'>\n"
           << "      <input type='hidden' name='thread_id' value='" << escapeHtml(payload.threadId) << "' />\n"
           << "      <input type='hidden' name='node_id' value='" << escapeHtml(payload.nodeId) << "' />\n"
           << "      <div class='form-group'>\n"
           << "        <textarea name='" << escapeHtml(inputName) << "' class='form-control' placeholder='" << escapeHtml(placeholder) << "' rows='3' required></textarea>\n"
           << "      </div>\n"
           << "      <button type='submit' class='btn btn-primary'>Submit Response</button>\n"
           << "    </form>\n"
           << "  </div>\n"
           << "</div>\n";
        return ss.str();
    }
};


// BreakpointManager adapter matching documentation specifications
using InterruptSignal = GraphInterruptException;

class BreakpointManager {
private:
    std::unordered_set<std::string> m_interruptedNodes;
    mutable std::mutex m_mutex;

public:
    void interruptBefore(const std::string& nodeName) { addBreakpoint(nodeName); }

    void addBreakpoint(const std::string& nodeName) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_interruptedNodes.insert(nodeName);
    }

    void removeBreakpoint(const std::string& nodeName) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_interruptedNodes.erase(nodeName);
    }

    bool hasBreakpoint(const std::string& nodeName) const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_interruptedNodes.find(nodeName) != m_interruptedNodes.end();
    }

    void checkAndInterrupt(const std::string& nodeName, const std::string& reason = "Human intervention required") const {
        if (hasBreakpoint(nodeName)) {
            InterruptPayload p;
            p.nodeId = nodeName;
            p.message = reason;
            p.actionRequired = "approve";
            p.resumeSameNode = false;
            np::interrupt(std::move(p));
        }
    }
};

} // namespace np

