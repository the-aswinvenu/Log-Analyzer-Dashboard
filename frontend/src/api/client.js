/**
 * Centralized Express API client.
 * The React frontend communicates strictly with Express (`/api/*`), remaining
 * completely decoupled from the C++ service networking library.
 */

export class ApiClientError extends Error {
  constructor(message, status = 500, code = "API_ERROR") {
    super(message);
    this.status = status;
    this.code = code;
  }
}

function buildQuery(params = {}) {
  const sp = new URLSearchParams();
  for (const [key, value] of Object.entries(params)) {
    if (value !== undefined && value !== null && value !== "") {
      sp.set(key, String(value));
    }
  }
  const qs = sp.toString();
  return qs ? `?${qs}` : "";
}

async function requestJson(path, params) {
  const url = `${path}${buildQuery(params)}`;
  let response;
  try {
    response = await fetch(url, {
      headers: { Accept: "application/json" },
    });
  } catch {
    throw new ApiClientError("Unable to reach Express backend server", 502, "NETWORK_ERROR");
  }

  let payload = null;
  try {
    payload = await response.json();
  } catch {
    payload = null;
  }

  if (!response.ok || (payload && payload.success === false)) {
    const errMsg =
      payload?.error?.message || `Request failed with HTTP ${response.status}`;
    const errCode = payload?.error?.code || "API_ERROR";
    throw new ApiClientError(errMsg, response.status, errCode);
  }

  return payload;
}

export const api = {
  getHealth: () => requestJson("/api/health"),
  getStatus: () => requestJson("/api/status"),

  listJobs: (params = {}) => requestJson("/api/jobs", params),
  getJob: (jobId) => requestJson(`/api/jobs/${encodeURIComponent(jobId)}`),

  queryLogs: (params = {}) => {
    const hasSearch = Boolean(params.q && String(params.q).trim());
    if (hasSearch) {
      return requestJson("/api/logs/search", params);
    }
    if (params.severity && String(params.severity).trim()) {
      const { severity, ...rest } = params;
      return requestJson(`/api/logs/severity/${encodeURIComponent(severity)}`, rest);
    }
    return requestJson("/api/logs", params);
  },

  getLogById: (id) => requestJson(`/api/logs/${encodeURIComponent(id)}`),
  getStatistics: (params = {}) => requestJson("/api/statistics", params),

  buildExportUrl: (format, params = {}) =>
    `/api/export${buildQuery({ ...params, format })}`,

  /**
   * Uploads a log file via XMLHttpRequest so the UI gets real upload progress %.
   */
  uploadLogFile: (file, onProgress) =>
    new Promise((resolve, reject) => {
      const xhr = new XMLHttpRequest();
      xhr.open("POST", "/api/upload");
      xhr.setRequestHeader("Accept", "application/json");

      xhr.upload.onprogress = (event) => {
        if (event.lengthComputable && typeof onProgress === "function") {
          const pct = Math.min(100, Math.round((event.loaded / event.total) * 100));
          onProgress(pct);
        }
      };

      xhr.onload = () => {
        let payload = null;
        try {
          payload = JSON.parse(xhr.responseText);
        } catch {
          payload = null;
        }
        if (xhr.status >= 200 && xhr.status < 300 && payload?.success !== false) {
          resolve(payload);
        } else {
          reject(
            new ApiClientError(
              payload?.error?.message || `Upload failed with HTTP ${xhr.status}`,
              xhr.status,
              payload?.error?.code || "UPLOAD_ERROR"
            )
          );
        }
      };

      xhr.onerror = () => {
        reject(new ApiClientError("Network error while uploading file", 502, "NETWORK_ERROR"));
      };

      const form = new FormData();
      form.append("file", file);
      xhr.send(form);
    }),
};
