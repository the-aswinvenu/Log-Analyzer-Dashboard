import React, { useState } from "react";
import { Check, Copy, X } from "lucide-react";
import { EventChip, SeverityBadge } from "./Common";
import { formatLogTimestamp } from "../utils/formatters";

export function LogDetailDrawer({ record, onClose }) {
  const [copied, setCopied] = useState(false);

  if (!record) return null;

  const ts = formatLogTimestamp(record);

  const handleCopy = async () => {
    try {
      await navigator.clipboard.writeText(record.rawLine || "");
      setCopied(true);
      setTimeout(() => setCopied(false), 1500);
    } catch {
      // Clipboard API may be unavailable on non-HTTPS contexts
    }
  };

  return (
    <div className="drawer-backdrop" onClick={onClose} role="dialog" aria-modal="true">
      <aside className="drawer-panel" onClick={(e) => e.stopPropagation()}>
        <div className="drawer-header">
          <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
            <SeverityBadge severity={record.severity} />
            <EventChip eventType={record.eventType} />
          </div>
          <button type="button" className="btn btn-sm" onClick={onClose} aria-label="Close drawer">
            <X size={15} />
          </button>
        </div>

        <div className="drawer-body">
          <div className="kv-grid">
            <div className="kv-item">
              <div className="kv-label">Record ID / Line #</div>
              <div className="kv-value mono">
                #{record.id} &bull; line {record.lineNumber}
              </div>
            </div>
            <div className="kv-item">
              <div className="kv-label">Job ID</div>
              <div className="kv-value mono">{record.jobId}</div>
            </div>
            <div className="kv-item">
              <div className="kv-label">Timestamp</div>
              <div className="kv-value mono">
                {ts.text} {ts.yearless && <span style={{ color: "var(--text-muted)" }}>(yearless)</span>}
              </div>
            </div>
            <div className="kv-item">
              <div className="kv-label">Format / Malformed</div>
              <div className="kv-value mono">
                {record.sourceFormat} &bull; {record.isMalformed ? "malformed" : "valid"}
              </div>
            </div>
            <div className="kv-item">
              <div className="kv-label">Hostname</div>
              <div className="kv-value mono">{record.hostname || "—"}</div>
            </div>
            <div className="kv-item">
              <div className="kv-label">Process / PID</div>
              <div className="kv-value mono">
                {record.processName || "—"}
                {record.pid !== null && record.pid !== undefined ? `[${record.pid}]` : ""}
              </div>
            </div>
            <div className="kv-item">
              <div className="kv-label">Extracted User</div>
              <div className="kv-value mono">{record.username || "—"}</div>
            </div>
            <div className="kv-item">
              <div className="kv-label">Source IP / Port</div>
              <div className="kv-value mono">
                {record.sourceIp || "—"}
                {record.sourcePort ? `:${record.sourcePort}` : ""}
              </div>
            </div>
          </div>

          <div>
            <div className="kv-label" style={{ marginBottom: 6 }}>
              Parsed Message
            </div>
            <div className="raw-line-box">{record.message || "—"}</div>
          </div>

          <div>
            <div
              style={{
                display: "flex",
                alignItems: "center",
                justifyContent: "space-between",
                marginBottom: 6,
              }}
            >
              <div className="kv-label" style={{ marginBottom: 0 }}>
                Original Raw Line
              </div>
              <button type="button" className="btn btn-sm" onClick={handleCopy}>
                {copied ? <Check size={13} /> : <Copy size={13} />}
                <span>{copied ? "Copied" : "Copy"}</span>
              </button>
            </div>
            <div className="raw-line-box">{record.rawLine}</div>
          </div>
        </div>
      </aside>
    </div>
  );
}
