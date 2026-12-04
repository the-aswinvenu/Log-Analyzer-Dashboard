import React, { useRef, useState } from "react";
import { BarChart3, CheckCircle2, FileText, UploadCloud } from "lucide-react";
import { api } from "../api/client";
import {
  EmptyState,
  ErrorBanner,
  JobStatusBadge,
  LoadingState,
} from "../components/Common";
import { formatBytes, formatNumber } from "../utils/formatters";

export function JobsPage({
  jobs,
  loading,
  maxFileSizeBytes,
  onJobSubmitted,
  onInspectLogs,
  onViewAnalytics,
}) {
  const fileInputRef = useRef(null);
  const [dragging, setDragging] = useState(false);
  const [uploading, setUploading] = useState(false);
  const [progress, setProgress] = useState(0);
  const [uploadError, setUploadError] = useState("");
  const [lastSubmitted, setLastSubmitted] = useState(null);

  const maxLimit = maxFileSizeBytes || 50 * 1024 * 1024;

  const startUpload = async (file) => {
    if (!file) return;
    setUploadError("");
    setLastSubmitted(null);

    if (file.size === 0) {
      setUploadError("Cannot upload an empty (0-byte) log file.");
      return;
    }
    if (file.size > maxLimit) {
      setUploadError(
        `File '${file.name}' (${formatBytes(file.size)}) exceeds the ${formatBytes(maxLimit)} maximum upload size.`
      );
      return;
    }

    setUploading(true);
    setProgress(0);
    try {
      const res = await api.uploadLogFile(file, setProgress);
      setLastSubmitted(res.data);
      onJobSubmitted?.(res.data);
    } catch (err) {
      setUploadError(err.message || "File upload failed.");
    } finally {
      setUploading(false);
    }
  };

  const handleDrop = (e) => {
    e.preventDefault();
    setDragging(false);
    const file = e.dataTransfer?.files?.[0];
    if (file) {
      startUpload(file);
    }
  };

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 18 }}>
      <section className="panel">
        <div className="panel-header">
          <div>
            <h2 className="panel-title">Upload Linux Log File</h2>
            <div className="panel-subtitle">
              Streamed securely via Express + Multer to the C++17 analyzer (max {formatBytes(maxLimit)})
            </div>
          </div>
        </div>

        <ErrorBanner message={uploadError} onDismiss={() => setUploadError("")} />

        {lastSubmitted && (
          <div className="banner banner-info">
            <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
              <CheckCircle2 size={16} />
              <span>
                Accepted <strong>{lastSubmitted.originalFilename}</strong> (job{" "}
                <span className="mono">{lastSubmitted.jobId}</span>) — live status polling active.
              </span>
            </div>
          </div>
        )}

        <div
          className={`dropzone ${dragging ? "dragging" : ""}`}
          onClick={() => !uploading && fileInputRef.current?.click()}
          onDragOver={(e) => {
            e.preventDefault();
            setDragging(true);
          }}
          onDragLeave={() => setDragging(false)}
          onDrop={handleDrop}
          role="button"
          tabIndex={0}
          onKeyDown={(e) => {
            if (e.key === "Enter" || e.key === " ") {
              fileInputRef.current?.click();
            }
          }}
        >
          <input
            ref={fileInputRef}
            type="file"
            accept=".log,.txt,.syslog,text/plain"
            style={{ display: "none" }}
            onChange={(e) => {
              const file = e.target.files?.[0];
              e.target.value = "";
              if (file) startUpload(file);
            }}
          />

          <UploadCloud size={30} color="var(--accent)" style={{ marginBottom: 8 }} />
          <div style={{ fontWeight: 600, marginBottom: 4 }}>
            {uploading
              ? `Uploading... ${progress}%`
              : "Drop a .log / syslog file here or click to browse"}
          </div>
          <div style={{ fontSize: 12, color: "var(--text-secondary)" }}>
            Supports BSD RFC 3164 (`syslog`, `auth.log`) and ISO-8601 / RFC 5424 logs
          </div>

          {uploading && (
            <div className="progress-track">
              <div className="progress-fill" style={{ width: `${progress}%` }} />
            </div>
          )}
        </div>
      </section>

      <section className="panel">
        <div className="panel-header">
          <div>
            <h2 className="panel-title">Processing Jobs</h2>
            <div className="panel-subtitle">
              Persisted in SQLite with Express callback synchronization
            </div>
          </div>
        </div>

        {loading && jobs.length === 0 ? (
          <LoadingState label="Loading processing jobs..." />
        ) : jobs.length === 0 ? (
          <EmptyState
            title="No jobs submitted yet"
            description="Upload a log file above to run parsing, security classification, and storage."
          />
        ) : (
          <div className="table-wrap">
            <table className="data-table">
              <thead>
                <tr>
                  <th>Status</th>
                  <th>Filename</th>
                  <th>Size</th>
                  <th>Lines (Parsed / Malformed / Unrec)</th>
                  <th>Created</th>
                  <th>Actions</th>
                </tr>
              </thead>
              <tbody>
                {jobs.map((job) => (
                  <tr key={job.jobId}>
                    <td>
                      <JobStatusBadge status={job.status} />
                    </td>
                    <td>
                      <div style={{ fontWeight: 500 }}>{job.originalFilename}</div>
                      <div className="mono" style={{ fontSize: 11, color: "var(--text-muted)" }}>
                        {job.jobId}
                      </div>
                      {job.errorMessage && (
                        <div style={{ fontSize: 12, color: "var(--sev-critical)", marginTop: 4 }}>
                          {job.errorMessage}
                        </div>
                      )}
                    </td>
                    <td className="mono">{formatBytes(job.fileSizeBytes)}</td>
                    <td className="mono">
                      {formatNumber(job.totalLines)} total (
                      <span style={{ color: "var(--sev-info)" }}>
                        {formatNumber(job.parsedLines)}
                      </span>{" "}
                      /{" "}
                      <span style={{ color: "var(--sev-critical)" }}>
                        {formatNumber(job.malformedLines)}
                      </span>{" "}
                      / {formatNumber(job.unrecognizedLines)})
                    </td>
                    <td className="mono" style={{ fontSize: 12, color: "var(--text-secondary)" }}>
                      {job.createdAt}
                    </td>
                    <td>
                      <div style={{ display: "flex", gap: 6 }}>
                        <button
                          type="button"
                          className="btn btn-sm"
                          disabled={job.status !== "COMPLETED"}
                          onClick={() => onInspectLogs(job.jobId)}
                        >
                          <FileText size={13} />
                          <span>Logs</span>
                        </button>
                        <button
                          type="button"
                          className="btn btn-sm"
                          disabled={job.status !== "COMPLETED"}
                          onClick={() => onViewAnalytics(job.jobId)}
                        >
                          <BarChart3 size={13} />
                          <span>Stats</span>
                        </button>
                      </div>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </section>
    </div>
  );
}
