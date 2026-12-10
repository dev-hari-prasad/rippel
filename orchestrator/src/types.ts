export type ProviderId = 'claude-code' | 'opencode' | 'codex' | 'antigravity';

export type BrowserSignalType =
  | 'popup'
  | 'download'
  | 'dialog'
  | 'console_error'
  | 'mfa_detected';

export interface BrowserSignal {
  type: BrowserSignalType;
  detail: string;
  url?: string;
  timestamp: number;
}

export type AgentEvent =
  | {
      id: string;
      parentId: string | null;
      threadId: string;
      timestamp: number;
      type: 'turn.start';
      provider: ProviderId;
      model?: string;
      prompt: string;
      checkpointId?: string;
    }
  | {
      id: string;
      parentId: string | null;
      threadId: string;
      timestamp: number;
      type: 'thinking';
      delta: string;
    }
  | {
      id: string;
      parentId: string | null;
      threadId: string;
      timestamp: number;
      type: 'message.delta';
      delta: string;
    }
  | {
      id: string;
      parentId: string | null;
      threadId: string;
      timestamp: number;
      type: 'tool.call';
      callId: string;
      toolName: string;
      input: Record<string, unknown>;
    }
  | {
      id: string;
      parentId: string | null;
      threadId: string;
      timestamp: number;
      type: 'tool.approval_required';
      approvalId: string;
      callId: string;
      action: string;
      reason: string;
      riskTier: 1 | 2 | 3;
      metadata?: Record<string, unknown>;
    }
  | {
      id: string;
      parentId: string | null;
      threadId: string;
      timestamp: number;
      type: 'tool.result';
      callId: string;
      ok: boolean;
      output: string;
      artifactPath?: string;
    }
  | {
      id: string;
      parentId: string | null;
      threadId: string;
      timestamp: number;
      type: 'browser.signal';
      signal: BrowserSignal;
    }
  | {
      id: string;
      parentId: string | null;
      threadId: string;
      timestamp: number;
      type: 'turn.completed';
      usage?: {
        inputTokens: number;
        outputTokens: number;
        cachedTokens?: number;
      };
      diffSummary?: string;
      error?: string;
    };

type DistributiveOmit<T, K extends PropertyKey> = T extends unknown
  ? Omit<T, K>
  : never;

export type NewAgentEvent = DistributiveOmit<AgentEvent, 'id' | 'timestamp'> & {
  id?: string;
  timestamp?: number;
};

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

export interface ApprovalDecision {
  approvalId: string;
  approved: boolean;
  decidedAt: number;
  reason?: string;
}
