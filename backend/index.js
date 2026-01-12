const express = require("express"); // Import Express framework
const multer = require("multer"); // Import Multer for file uploads
const upload = multer({ dest: "uploads/" }); // Set destination for uploaded files
const fs = require("fs"); // Import File System module
const readline = require("readline"); // Import Readline module for reading files line by line

const app = express(); // Create an Express application
const PORT = 3000;
let lineCount = 0; // Initialize line count

app.get("/", (req, res) => {
  // Define a route for the root URL
  res.send("Hello World"); //Confirm server is running
});

app.post("/upload", upload.single("file"), (req, res) => {
  // Handle file upload
  // console.log(req.file);
  if (!req.file) {
    return res.status(400).send("No file uploaded."); // Error handling for no file
  }
//   res.send("File uploaded successfully");
  const readableStream = fs.createReadStream(req.file.path); // Create a readable stream from the uploaded file
  const rl = readline.createInterface({
    // Create a readline interface
    input: readableStream,
    crlfDelay: Infinity,
  });
  rl.on("line", (line) => {
    // Read file line by line
    lineCount++;
  });
  rl.on("close", () => {
    console.log(`Total lines: ${lineCount}`);
    res.send("File uploaded and processed successfully");
  });
});

app.listen(PORT, () => {
  console.log(`Server listening on port ${PORT}`);
});
