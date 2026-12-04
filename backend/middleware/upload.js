const crypto = require("crypto");
const fs = require("fs");
const multer = require("multer");
const config = require("../config");

fs.mkdirSync(config.uploadDir, { recursive: true });

// Generate strictly opaque hex uploadIds (matches C++ UploadResolver `[A-Za-z0-9_-]{8,128}`).
// User-supplied filenames are never used on disk to prevent path traversal.
const storage = multer.diskStorage({
  destination: (_req, _file, cb) => cb(null, config.uploadDir),
  filename: (_req, _file, cb) => cb(null, crypto.randomBytes(16).toString("hex")),
});

const uploadMiddleware = multer({
  storage,
  limits: {
    fileSize: config.maxFileSizeBytes,
    files: 1,
  },
});

module.exports = uploadMiddleware;
