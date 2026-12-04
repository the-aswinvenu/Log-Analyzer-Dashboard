import React, { useEffect, useState } from "react";
import { ChevronLeft, ChevronRight, Download, Search, X } from "lucide-react";
import { api } from "../api/client";
import {
  EmptyState,
  ErrorBanner,
  EventChip,
  LoadingState,
  SeverityBadge,
} from "../components/Common";
import { LogDetailDrawer } from "../components/LogDetailDrawer";
import {
  EVENT_TYPES,
  SEVERITIES,
  formatLogTimestamp,
  formatNumber,
} from "../utils/formatters";

export function ExplorerPage({ selectedJobId, filters, onFiltersChange, refreshTick }) {
  const [searchDraft, setSearchDraft] = useState(filters.q || "");
  const [result, setResult] = useState({ items: [], meta: { total: 0, page: 1, limit: 50, totalPages: 0 } });
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState("");
  const [selectedRecord, setSelectedRecord] = useState(null);

  useEffect(() => {
    setSearchDraft(filters.q || "");
  }, [filters.q]);

  useEffect(() => {
    let active = true;
    const loadLogs = async () => {
      setLoading(true);
      setError("");
      try {
        const res = await api.queryLogs({
          ...filters,
          jobId: selectedJobId || undefined,
        });
        if (active) {
          setResult({
            items: res.data || [],
            meta: res.meta || { total: 0, page: 1, limit: 50, totalPages: 0 },
          });
        }
      } catch (err) {
        if (active) {
          setError(err.message || "Failed to load log records");
        }
      } finally {
        if (active) {
          setLoading(false);
        }
      }
    };
    loadLogs();
    return () => {
      active = false;
    };
  }, [filters, selectedJobId, refreshTick]);

  const updateFilter = (patch) => {
    onFiltersChange({ ...filters, ...patch, page: 1 });
  };

  const handleSearchSubmit = (e) => {
    e.preventDefault();
    updateFilter({ q: searchDraft.trim() });
  };

  const clearFilters = () => {
    setSearchDraft("");
    onFiltersChange({
      q: "",
      severity: "",
      eventType: "",
      process: "",
      host: "",
      sourceIp: "",
      username: "",
      includeMalformed: "true",
      sortBy: "id",
      sortOrder: "asc",
      page: 1,
      limit: filters.limit || 50,
    });
  };

  const activeExportParams = {
    ...filters,
    jobId: selectedJobId || undefined,
  };
  delete activeExportParams.page;
  delete activeExportParams.limit;

  const { page = 1, totalPages = 0, total = 0, limit = 50 } = result.meta;

  return (
    <div className="panel">
      <div className="panel-header" style={{ flexWrap: "wrap" }}>
        <div>
          <h2 className="panel-title">Log Explorer</h2>
          <div className="panel-subtitle">
            {formatNumber(total)} matching record(s)
            {selectedJobId ? ` • scoped to job ${selectedJobId.slice(0, 8)}...` : ""}
          </div>
        </div>

        <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
          <a
            className="btn btn-sm"
            href={api.buildExportUrl("csv", activeExportParams)}
            download
          >
            <Download size={13} />
            <span>CSV</span>
          </a>
          <a
            className="btn btn-sm"
            href={api.buildExportUrl("jsonl", activeExportParams)}
            download
          >
            <Download size={13} />
            <span>JSONL</span>
          </a>
          <a
            className="btn btn-sm"
            href={api.buildExportUrl("txt", activeExportParams)}
            download
          >
            <Download size={13} />
            <span>TXT</span>
          </a>
        </div>
      </div>

      <form className="filter-bar" onSubmit={handleSearchSubmit}>
        <div className="search-box">
          <Search size={15} />
          <input
            type="text"
            className="control-input"
            placeholder="Search message, raw line, process, IP, user..."
            value={searchDraft}
            onChange={(e) => setSearchDraft(e.target.value)}
          />
        </div>

        <button type="submit" className="btn btn-primary">
          Search
        </button>

        <select
          aria-label="Severity filter"
          className="control-select"
          value={filters.severity || ""}
          onChange={(e) => updateFilter({ severity: e.target.value })}
        >
          <option value="">All Severities</option>
          {SEVERITIES.map((sev) => (
            <option key={sev} value={sev}>
              {sev}
            </option>
          ))}
        </select>

        <select
          aria-label="Event type filter"
          className="control-select"
          value={filters.eventType || ""}
          onChange={(e) => updateFilter({ eventType: e.target.value })}
        >
          <option value="">All Event Types</option>
          {EVENT_TYPES.map((evt) => (
            <option key={evt} value={evt}>
              {evt}
            </option>
          ))}
        </select>

        <input
          type="text"
          className="control-input"
          style={{ width: 130 }}
          placeholder="Process..."
          value={filters.process || ""}
          onChange={(e) => updateFilter({ process: e.target.value })}
        />

        <input
          type="text"
          className="control-input"
          style={{ width: 135 }}
          placeholder="Source IP..."
          value={filters.sourceIp || ""}
          onChange={(e) => updateFilter({ sourceIp: e.target.value })}
        />

        <label
          style={{
            display: "inline-flex",
            alignItems: "center",
            gap: 6,
            fontSize: 12,
            color: "var(--text-secondary)",
            cursor: "pointer",
          }}
        >
          <input
            type="checkbox"
            checked={filters.includeMalformed !== "false"}
            onChange={(e) =>
              updateFilter({ includeMalformed: e.target.checked ? "true" : "false" })
            }
          />
          Include malformed
        </label>

        <button type="button" className="btn btn-sm" onClick={clearFilters}>
          <X size={13} />
          <span>Reset</span>
        </button>
      </form>

      <ErrorBanner message={error} onDismiss={() => setError("")} />

      {loading ? (
        <LoadingState label="Querying SQLite log records..." />
      ) : result.items.length === 0 ? (
        <EmptyState
          title="No matching log lines"
          description="Try widening your search query, severity filter, or job scope."
        />
      ) : (
        <>
          <div className="table-wrap">
            <table className="data-table">
              <thead>
                <tr>
                  <th>Line</th>
                  <th>Timestamp</th>
                  <th>Severity</th>
                  <th>Event</th>
                  <th>Host / Process</th>
                  <th>Entity</th>
                  <th>Message</th>
                </tr>
              </thead>
              <tbody>
                {result.items.map((rec) => {
                  const ts = formatLogTimestamp(rec);
                  return (
                    <tr
                      key={rec.id}
                      className="clickable"
                      onClick={() => setSelectedRecord(rec)}
                    >
                      <td className="mono" style={{ color: "var(--text-muted)" }}>
                        {rec.lineNumber}
                      </td>
                      <td className="mono" style={{ whiteSpace: "nowrap" }}>
                        {ts.text}
                        {ts.yearless && (
                          <span style={{ color: "var(--text-muted)", marginLeft: 5 }}>
                            (no yr)
                          </span>
                        )}
                      </td>
                      <td>
                        <SeverityBadge severity={rec.severity} />
                      </td>
                      <td>
                        <EventChip eventType={rec.eventType} />
                      </td>
                      <td className="mono" style={{ whiteSpace: "nowrap" }}>
                        {rec.hostname ? `${rec.hostname}/` : ""}
                        {rec.processName || "—"}
                        {rec.pid !== null && rec.pid !== undefined ? `[${rec.pid}]` : ""}
                      </td>
                      <td className="mono" style={{ whiteSpace: "nowrap", color: "var(--text-secondary)" }}>
                        {[rec.username, rec.sourceIp].filter(Boolean).join(" @ ") || "—"}
                      </td>
                      <td className="truncate-cell mono">{rec.message || rec.rawLine}</td>
                    </tr>
                  );
                })}
              </tbody>
            </table>
          </div>

          <div
            style={{
              display: "flex",
              alignItems: "center",
              justifyContent: "space-between",
              marginTop: 14,
              flexWrap: "wrap",
              gap: 10,
            }}
          >
            <div style={{ fontSize: 12, color: "var(--text-secondary)" }}>
              Page {page} of {Math.max(1, totalPages)} &bull; {formatNumber(total)} total rows
            </div>

            <div style={{ display: "flex", alignItems: "center", gap: 8 }}>
              <select
                aria-label="Rows per page"
                className="control-select"
                value={limit}
                onChange={(e) => updateFilter({ limit: Number(e.target.value) })}
              >
                {[25, 50, 100, 250].map((sz) => (
                  <option key={sz} value={sz}>
                    {sz} / page
                  </option>
                ))}
              </select>

              <button
                type="button"
                className="btn btn-sm"
                disabled={page <= 1}
                onClick={() => onFiltersChange({ ...filters, page: page - 1 })}
              >
                <ChevronLeft size={14} />
                <span>Prev</span>
              </button>
              <button
                type="button"
                className="btn btn-sm"
                disabled={page >= totalPages}
                onClick={() => onFiltersChange({ ...filters, page: page + 1 })}
              >
                <span>Next</span>
                <ChevronRight size={14} />
              </button>
            </div>
          </div>
        </>
      )}

      <LogDetailDrawer record={selectedRecord} onClose={() => setSelectedRecord(null)} />
    </div>
  );
}
