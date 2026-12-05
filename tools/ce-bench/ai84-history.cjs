const fs = require('node:fs/promises');
const { randomUUID } = require('node:crypto');
const { homedir } = require('node:os');
const { dirname, join } = require('node:path');
const { setTimeout: delay } = require('node:timers/promises');

const DEFAULT_HISTORY = join(homedir(), 'Library', 'Application Support', 'AI84', 'history.json');
const MAX_ENTRIES = 50;

function validEntry(entry) {
  return entry && typeof entry.question === 'string' && entry.question.trim().length > 0 &&
    typeof entry.answer === 'string' && entry.answer.trim().length > 0;
}

// JSON array in chronological order. Keep any extra fields in older records.
async function readHistory(filePath = DEFAULT_HISTORY) {
  let content;
  try {
    content = await fs.readFile(filePath, 'utf8');
  } catch (error) {
    if (error.code === 'ENOENT') return [];
    throw error;
  }
  const entries = JSON.parse(content);
  if (!Array.isArray(entries) || !entries.every(validEntry)) {
    throw new Error('Invalid AI84 history file; original preserved');
  }
  return entries;
}

async function acquireLock(filePath) {
  const expires = Date.now() + 5000;
  for (;;) {
    try {
      return await fs.open(filePath, 'wx', 0o600);
    } catch (error) {
      if (error.code !== 'EEXIST') throw error;
      if (Date.now() >= expires) {
        throw new Error('AI84 history is locked. If a writer crashed, close every bridge before removing ' + filePath);
      }
      await delay(30 + Math.random() * 40);
    }
  }
}

async function appendHistory(question, answer, filePath = DEFAULT_HISTORY) {
  if (!validEntry({ question, answer }) || question.length > 4096 || answer.length > 32768) {
    throw new Error('AI84 history requires a nonempty question and answer within the entry size limit');
  }
  await fs.mkdir(dirname(filePath), { recursive: true, mode: 0o700 });
  const lockPath = filePath + '.lock';
  const lock = await acquireLock(lockPath);
  const tempPath = filePath + '.' + randomUUID() + '.tmp';
  try {
    const entries = await readHistory(filePath);
    entries.push({ question: question.trim(), answer: answer.trim() });
    const content = JSON.stringify(entries.slice(-MAX_ENTRIES), null, 2) + '\n';
    await fs.writeFile(tempPath, content, { mode: 0o600, flag: 'wx', flush: true });
    await fs.rename(tempPath, filePath);
  } finally {
    try {
      await fs.rm(tempPath, { force: true });
    } finally {
      await lock.close();
      await fs.unlink(lockPath);
    }
  }
}

module.exports = { DEFAULT_HISTORY, MAX_ENTRIES, readHistory, appendHistory };
