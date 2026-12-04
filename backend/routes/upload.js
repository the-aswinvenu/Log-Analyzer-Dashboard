const crypto = require("crypto");
const fs = require("fs/promises");
const express = require("express");
const uploadMiddleware = require("../middleware/upload");
const { AppError } = require("../middleware/errorHandler");
const { requestJson } = require("../services/cppClient");

const router = express.Router();

async function handleUpload(req, res) {
  if (!req.file) {
    throw new AppError(400, "VALIDATION_ERROR", "No file uploaded in form field 'file'");
  }

  if (req.file.size === 0) {
    await fs.unlink(req.file.path).catch(() => {});
    throw new AppError(400, "VALIDATION_ERROR", "Uploaded file must not be empty");
  }

  const jobId = crypto.randomUUID();
  const uploadId = req.file.filename;
  const originalFilename = req.file.originalname || "uploaded.log";

  try {
    const upstream = await requestJson("/api/v1/jobs", {
      method: "POST",
      body: { jobId, uploadId, originalFilename },
    });

    if (upstream.status >= 400) {
      await fs.unlink(req.file.path).catch(() => {});
    }

    if (upstream.payload) {
      return res.status(upstream.status).json(upstream.payload);
    }
    return res.status(upstream.status).json({
      success: false,
      error: { code: "UPSTREAM_ERROR", message: "Unexpected response from C++ service" },
    });
  } catch (err) {
    await fs.unlink(req.file.path).catch(() => {});
    throw err;
  }
}

router.post("/api/upload", uploadMiddleware.single("file"), handleUpload);
router.post("/upload", uploadMiddleware.single("file"), handleUpload);

module.exports = router;
