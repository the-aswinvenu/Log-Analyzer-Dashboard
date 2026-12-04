const express = require("express");
const { Readable } = require("stream");
const { requestJson, openExportStream } = require("../services/cppClient");
const { getCallback } = require("../services/jobTracker");

const router = express.Router();

function forwardJson(upstream, res) {
  if (upstream.payload) {
    return res.status(upstream.status).json(upstream.payload);
  }
  return res.status(upstream.status).json({
    success: false,
    error: { code: "UPSTREAM_ERROR", message: "Invalid JSON from C++ service" },
  });
}

router.get("/health", async (_req, res) => {
  try {
    const cpp = await requestJson("/health");
    return res.status(200).json({
      success: true,
      data: {
        express: "ok",
        cppService: cpp.payload?.data || null,
      },
    });
  } catch (err) {
    return res.status(503).json({
      success: false,
      error: { code: err.code || "CPP_SERVICE_UNAVAILABLE", message: err.message },
    });
  }
});

router.get("/status", async (_req, res) => {
  const upstream = await requestJson("/api/v1/status");
  return forwardJson(upstream, res);
});

router.get("/jobs", async (req, res) => {
  const upstream = await requestJson("/api/v1/jobs", { query: req.query });
  return forwardJson(upstream, res);
});

router.get("/jobs/:id", async (req, res) => {
  const upstream = await requestJson(`/api/v1/jobs/${encodeURIComponent(req.params.id)}`);
  if (upstream.status === 200 && upstream.payload?.data) {
    const cb = getCallback(req.params.id);
    if (cb) {
      upstream.payload.data.callbackReceivedAt = cb.receivedAt;
    }
  }
  return forwardJson(upstream, res);
});

router.get("/logs", async (req, res) => {
  const upstream = await requestJson("/api/v1/logs", { query: req.query });
  return forwardJson(upstream, res);
});

router.get("/logs/search", async (req, res) => {
  const upstream = await requestJson("/api/v1/logs/search", { query: req.query });
  return forwardJson(upstream, res);
});

router.get("/logs/severity/:level", async (req, res) => {
  const upstream = await requestJson(
    `/api/v1/logs/severity/${encodeURIComponent(req.params.level)}`,
    { query: req.query }
  );
  return forwardJson(upstream, res);
});

router.get("/logs/:id", async (req, res) => {
  const upstream = await requestJson(`/api/v1/logs/${encodeURIComponent(req.params.id)}`);
  return forwardJson(upstream, res);
});

router.get("/statistics", async (req, res) => {
  const upstream = await requestJson("/api/v1/statistics", { query: req.query });
  return forwardJson(upstream, res);
});

router.get("/export", async (req, res) => {
  const controller = new AbortController();
  res.on("close", () => {
    if (!res.writableEnded) {
      controller.abort();
    }
  });

  const upstream = await openExportStream(req.query, controller.signal);
  if (!upstream.ok) {
    const errText = await upstream.text();
    res.status(upstream.status);
    try {
      return res.json(JSON.parse(errText));
    } catch {
      return res.send(errText);
    }
  }

  const contentType = upstream.headers.get("content-type");
  const contentDisposition = upstream.headers.get("content-disposition");
  if (contentType) {
    res.setHeader("Content-Type", contentType);
  }
  if (contentDisposition) {
    res.setHeader("Content-Disposition", contentDisposition);
  }

  if (!upstream.body) {
    return res.end();
  }

  const nodeStream = Readable.fromWeb(upstream.body);
  nodeStream.on("error", () => {
    if (!res.writableEnded) {
      res.destroy();
    }
  });
  nodeStream.pipe(res);
  return undefined;
});

module.exports = router;
