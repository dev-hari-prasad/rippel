export type CuaEffect =
  | 'confirmed'
  | 'unverifiable'
  | 'suspected_noop'
  | 'refused';

export type CuaRetrySafety = 'NotStarted' | 'Completed' | 'Unknown';

export interface CuaActionResult<T = unknown> {
  ok: boolean;
  effect: CuaEffect;
  retrySafety: CuaRetrySafety;
  data?: T;
  reason?: string;
}

export interface CuaDriverBackend {
  listApps(): Promise<Array<{ name: string; pid: number; focused: boolean }>>;
  getWindowState(appName: string): Promise<{
    title: string;
    bounds: { x: number; y: number; width: number; height: number };
  }>;
  click(x: number, y: number): Promise<CuaActionResult>;
  typeText(text: string): Promise<CuaActionResult>;
  zoom(region: { x: number; y: number; width: number; height: number }): Promise<
    CuaActionResult<{ imageBase64: string }>
  >;
}

/**
 * Optional OS Computer-Use Fallback (`@trycua/cua-driver`, MIT).
 * Exposes background-first `computer` API inside Ripplewright with explicit
 * effect verification and retry-safety guarantees.
 */
export class CuaFallback {
  constructor(private readonly backend?: CuaDriverBackend) {}

  isAvailable(): boolean {
    return this.backend !== undefined;
  }

  async listApps() {
    if (!this.backend) {
      return {
        ok: false,
        effect: 'refused' as const,
        retrySafety: 'NotStarted' as const,
        reason: 'CUA driver not configured',
      };
    }
    const apps = await this.backend.listApps();
    return {
      ok: true,
      effect: 'confirmed' as const,
      retrySafety: 'Completed' as const,
      data: apps,
    };
  }

  async getWindowState(appName: string) {
    if (!this.backend) {
      return {
        ok: false,
        effect: 'refused' as const,
        retrySafety: 'NotStarted' as const,
        reason: 'CUA driver not configured',
      };
    }
    const state = await this.backend.getWindowState(appName);
    return {
      ok: true,
      effect: 'confirmed' as const,
      retrySafety: 'Completed' as const,
      data: state,
    };
  }

  async click(x: number, y: number): Promise<CuaActionResult> {
    if (!this.backend) {
      return {
        ok: false,
        effect: 'refused',
        retrySafety: 'NotStarted',
        reason: 'CUA driver not configured',
      };
    }
    return this.backend.click(x, y);
  }

  async typeText(text: string): Promise<CuaActionResult> {
    if (!this.backend) {
      return {
        ok: false,
        effect: 'refused',
        retrySafety: 'NotStarted',
        reason: 'CUA driver not configured',
      };
    }
    return this.backend.typeText(text);
  }

  async zoom(region: { x: number; y: number; width: number; height: number }) {
    if (!this.backend) {
      return {
        ok: false,
        effect: 'refused' as const,
        retrySafety: 'NotStarted' as const,
        reason: 'CUA driver not configured',
      };
    }
    return this.backend.zoom(region);
  }
}
