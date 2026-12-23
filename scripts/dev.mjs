import { spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const rootDir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const devToken = process.env.RIPPLE_DEV_TOKEN || randomBytes(24).toString('base64url');

const env = {
  ...process.env,
  RIPPLE_HOME: process.env.RIPPLE_HOME || path.join(rootDir, '.ripple', 'dev-home'),
  RIPPLE_DEV_TOKEN: devToken,
  VITE_RIPPLE_RPC_TOKEN: devToken,
  VITE_RIPPLE_RPC_URL: '/rpc',
};

// RIPPLE_ORCHESTRATOR=go runs the Go sidecar (orchestrator-go/) instead of
// the TypeScript one; both serve the same API on 127.0.0.1:4280.
const useGo = process.env.RIPPLE_ORCHESTRATOR === 'go';
const orchestrator = useGo
  ? spawn('go', ['run', './cmd/ripple-orchestrator'], {
      cwd: path.join(rootDir, 'orchestrator-go'),
      env,
      stdio: 'inherit',
    })
  : spawn('npm', ['run', 'dev'], {
      cwd: path.join(rootDir, 'orchestrator'),
      env,
      stdio: 'inherit',
    });

const children = [
  orchestrator,
  spawn('npm', ['run', 'dev'], {
    cwd: path.join(rootDir, 'agent-ui'),
    env,
    stdio: 'inherit',
  }),
];

function shutdown() {
  for (const child of children) {
    if (!child.killed) child.kill('SIGTERM');
  }
  process.exit(0);
}

process.on('SIGINT', shutdown);
process.on('SIGTERM', shutdown);

console.log(`Starting Ripple Orchestrator${useGo ? ' [go]' : ''} (127.0.0.1:4280) + Agent UI (http://127.0.0.1:4281)...`);
