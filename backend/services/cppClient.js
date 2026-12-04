const config = require("../config");
const { AppError } = require("../middleware/errorHandler");

function buildUrl(pathname, queryObj) {
  const url = new URL(pathname, config.cppServiceUrl);
  if (queryObj) {
    for (const [key, val] of Object.entries(queryObj)) {
      if (val !== undefined && val !== null && val !== "") {
        url.searchParams.set(key, String(val));
      }
    }
  }
  return url;
}

async function requestJson(pathname, { method = "GET", body = undefined, query = undefined } = {}) {
  const url = buildUrl(pathname, query);
  const options = {
    method,
    headers: { Accept: "application/json" },
    signal: AbortSignal.timeout(config.cppTimeoutMs),
  };

  if (body !== undefined) {
    options.headers["Content-Type"] = "application/json";
    options.body = JSON.stringify(body);
  }

  let response;
  try {
    response = await fetch(url, options);
  } catch (err) {
    if (err && (err.name === "TimeoutError" || err.name === "AbortError")) {
      throw new AppError(504, "CPP_SERVICE_TIMEOUT", "C++ analysis service timed out");
    }
    throw new AppError(502, "CPP_SERVICE_UNAVAILABLE", "C++ analysis service is unreachable");
  }

  let payload = null;
  const text = await response.text();
  if (text) {
    try {
      payload = JSON.parse(text);
    } catch {
      payload = null;
    }
  }

  return { status: response.status, payload };
}

async function openExportStream(query, signal) {
  const url = buildUrl("/api/v1/export", query);
  try {
    return await fetch(url, {
      method: "GET",
      signal,
    });
  } catch (err) {
    if (err && err.name === "AbortError") {
      throw err;
    }
    throw new AppError(502, "CPP_SERVICE_UNAVAILABLE", "C++ analysis service is unreachable");
  }
}

module.exports = { requestJson, openExportStream };
