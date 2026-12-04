const express = require("express");
const { recordCallback } = require("../services/jobTracker");

const router = express.Router();

// Internal callback endpoint invoked by C++ service upon job completion or failure.
router.post("/jobs/callback", (req, res) => {
  const payload = req.body;
  if (
    !payload ||
    typeof payload.jobId !== "string" ||
    !payload.jobId ||
    typeof payload.status !== "string" ||
    !payload.status
  ) {
    return res.status(400).json({
      success: false,
      error: { code: "VALIDATION_ERROR", message: "Invalid callback payload" },
    });
  }

  recordCallback(payload);
  return res.status(200).json({ success: true, data: { received: true } });
});

module.exports = router;
