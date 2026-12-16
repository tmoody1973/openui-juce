// Prints the system prompt the reference generator (@openuidev/lang-core) builds from a LibrarySpec and prompt options.
// Usage: node prompt.mjs <spec.json> <options.json> > prompt.txt
// The output is written as-is, with no trailing newline, so it can be compared byte for byte with the C++ generator.
import { readFileSync } from 'node:fs';

// lang-core samples prompt generations to its telemetry endpoint unless one of these is set. Nothing leaves this machine.
process.env.OPENUI_TELEMETRY_DISABLED = '1';
process.env.DO_NOT_TRACK = '1';

const [specPath, optionsPath] = process.argv.slice(2);
if (!specPath || !optionsPath) throw new Error('usage: node prompt.mjs <spec.json> <options.json>');

const { generateSystemPrompt } = await import('@openuidev/lang-core');
const library = JSON.parse(readFileSync(specPath, 'utf8'));
const promptOptions = JSON.parse(readFileSync(optionsPath, 'utf8'));
process.stdout.write(generateSystemPrompt({ library, promptOptions }));
