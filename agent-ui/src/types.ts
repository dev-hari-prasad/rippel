export type ProviderId = 'claude-code' | 'opencode' | 'codex' | 'antigravity';

export type VaultItemType = 'login' | 'card' | 'identity' | 'env_secret';
export type VaultAccessPolicy = 'always_allow' | 'ask_every_time' | 'never';

export interface VaultItemMetadata {
  id: string;
  type: VaultItemType;
  label: string;
  allowedOrigin: string;
  usernameHint?: string;
  policy: VaultAccessPolicy;
}

export interface ProviderAuthStatus {
  provider: ProviderId;
  installed: boolean;
  authenticated: boolean;
  detail: string;
}

export interface ThreadMetadata {
  threadId: string;
  title: string;
  repoPath: string;
  worktreePath?: string;
  devPort?: number;
  containerId: string;
  provider: ProviderId;
  model?: string;
  createdAt: number;
  updatedAt: number;
}

export interface AgentEvent {
  id: string;
  parentId: string | null;
  threadId: string;
  timestamp: number;
  type:
    | 'turn.start'
    | 'thinking'
    | 'message.delta'
    | 'tool.call'
    | 'tool.approval_required'
    | 'tool.result'
    | 'browser.signal'
    | 'turn.completed';
  provider?: ProviderId;
  model?: string;
  prompt?: string;
  checkpointId?: string;
  delta?: string;
  callId?: string;
  toolName?: string;
  input?: Record<string, unknown>;
  approvalId?: string;
  action?: string;
  reason?: string;
  riskTier?: 1 | 2 | 3;
  ok?: boolean;
  output?: string;
  signal?: { type: string; detail: string; url?: string };
  usage?: { inputTokens: number; outputTokens: number; cachedTokens?: number };
  diffSummary?: string;
  error?: string;
}
