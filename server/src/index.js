import { createApp } from './app.js';
import { loadConfig } from './config.js';
import { createDatabase } from './db.js';
import { checkEngineBinary } from './engineClient.js';

const config = loadConfig();
const db = createDatabase(config.dbPath);
const app = createApp({ config, db });

const server = app.listen(config.port, config.host, async () => {
  const engine = await checkEngineBinary(config.detectorPath);
  console.log(`Plagiarism Review Server listening at http://${config.host}:${config.port}`);
  console.log(`Database: ${config.dbPath}`);
  if (engine.available) {
    console.log(`C++ engine ready: ${engine.detectorPath}`);
  } else {
    console.warn(`C++ engine not built yet: ${engine.reason}`);
  }
});

function shutdown() {
  server.close(() => {
    db.close();
    process.exit(0);
  });
}

process.on('SIGINT', shutdown);
process.on('SIGTERM', shutdown);
