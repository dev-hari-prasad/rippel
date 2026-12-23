// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

/**
 * @fileoverview
 * 'settings-ripple-ai-page' is the AI section of ripple://settings: model
 * providers (bring your own OpenAI-compatible key), the native agent's
 * behaviour and the status of the coding CLIs. It talks to the local agent
 * sidecar; the browser only tells it where the sidecar is
 * (RippleAiSettingsHandler). API keys go straight to the sidecar, which keeps
 * them in the macOS Keychain, and are never read back.
 */
import 'chrome://resources/cr_elements/cr_action_menu/cr_action_menu.js';
import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import 'chrome://resources/cr_elements/cr_icon_button/cr_icon_button.js';
import 'chrome://resources/cr_elements/cr_input/cr_input.js';
import 'chrome://resources/cr_elements/cr_textarea/cr_textarea.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '../settings_page/settings_section.js';

import type {CrActionMenuElement} from 'chrome://resources/cr_elements/cr_action_menu/cr_action_menu.js';
import {sendWithPromise} from 'chrome://resources/js/cr.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getSearchManager} from '../search_settings.js';
import type {SettingsPlugin} from '../settings_main/settings_plugin.js';

import {getCss} from './ripple_ai_page.css.js';
import {getHtml} from './ripple_ai_page.html.js';

export type ProfileKind = 'ripple'|'chatgpt'|'openai-compatible';
export type ApprovalMode = 'auto'|'ask-exec'|'ask-all'|'read-only';

export interface AgentProfile {
  id: string;
  kind: ProfileKind;
  label?: string;
  baseUrl?: string;
  wire?: string;
  model?: string;
  contextWindow?: number;
  reasoningEffort?: string;
  temperature?: number;
  maxOutputTokens?: number;
  account?: string;
}

export interface AgentProfileStatus extends AgentProfile {
  default: boolean;
  configured: boolean;
  hasKey: boolean;
  keyHint?: string;
}

interface AgentConfig {
  profiles: AgentProfileStatus[];
  presets?: AgentProfile[];
  default: string;
  approval: ApprovalMode|'';
  maxSteps: number;
  webFetchEnabled: boolean;
  parallelTools: boolean;
  customInstructions: string;
}

export interface CliStatus {
  provider: string;
  installed: boolean;
  authenticated: boolean;
  detail?: string;
}

interface TestResult {
  ok: boolean;
  latencyMs: number;
  error?: string;
}

interface AgentResponse {
  status: number;
  body: string;
}

/** The provider being added or edited in the dialog. */
export interface ProviderDraft {
  isNew: boolean;
  presetId: string;
  profile: AgentProfile;
  hasKey: boolean;
  keyHint: string;
  apiKey: string;
  removeKey: boolean;
  models: string[];
}

const APPROVAL_OPTIONS: Array<{value: ApprovalMode, label: string}> = [
  {value: 'ask-exec', label: 'Ask before running commands'},
  {value: 'ask-all', label: 'Ask before every change'},
  {value: 'auto', label: 'Run automatically'},
  {value: 'read-only', label: 'Read only'},
];

const EFFORT_OPTIONS = ['', 'low', 'medium', 'high'];

const EMPTY_CONFIG: AgentConfig = {
  profiles: [],
  default: '',
  approval: '',
  maxSteps: 0,
  webFetchEnabled: false,
  parallelTools: false,
  customInstructions: '',
};

const EMPTY_DRAFT: ProviderDraft = {
  isNew: false,
  presetId: '',
  profile: {id: '', kind: 'openai-compatible'},
  hasKey: false,
  keyHint: '',
  apiKey: '',
  removeKey: false,
  models: [],
};

const CLI_NAMES: Record<string, string> = {
  'ripple': 'Ripple agent',
  'claude-code': 'Claude Code',
  'opencode': 'OpenCode',
  'codex': 'Codex',
  'antigravity': 'Antigravity',
};

class ApiError extends Error {
  status: number;
  constructor(status: number, message: string) {
    super(message);
    this.status = status;
  }
}

export class SettingsRippleAiPageElement extends CrLitElement implements
    SettingsPlugin {
  static get is() {
    return 'settings-ripple-ai-page';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      loading_: {type: Boolean},
      connected_: {type: Boolean},
      error_: {type: String},
      config_: {type: Object},
      presets_: {type: Array},
      clis_: {type: Array},
      testResults_: {type: Object},
      draft_: {type: Object},
      saving_: {type: Boolean},
      menuProfileId_: {type: String},
    };
  }

  protected accessor loading_: boolean = true;
  protected accessor connected_: boolean = false;
  protected accessor error_: string = '';
  protected accessor config_: AgentConfig|null = null;
  protected accessor presets_: AgentProfile[] = [];
  protected accessor clis_: CliStatus[] = [];
  protected accessor testResults_: Record<string, string> = {};
  protected accessor draft_: ProviderDraft|null = null;
  protected accessor saving_: boolean = false;
  protected accessor menuProfileId_: string = '';

  protected readonly approvalOptions_ = APPROVAL_OPTIONS;
  protected readonly effortOptions_ = EFFORT_OPTIONS;


  override connectedCallback() {
    super.connectedCallback();
    this.load_();
  }

  // SettingsPlugin implementation
  async searchContents(query: string) {
    const searchRequest = await getSearchManager().search(query, this);
    return searchRequest.getSearchResult();
  }

  // The browser starts Ripple's agent service if needed and makes the
  // request (RippleAiSettingsHandler); the page never sees the token.
  private async request_<T>(path: string, init: RequestInit = {}): Promise<T> {
    const response: AgentResponse = await sendWithPromise(
        'rippleAgentRequest', init.method || 'GET', path,
        typeof init.body === 'string' ? init.body : '');
    let data: unknown = null;
    if (response.body) {
      try {
        data = JSON.parse(response.body);
      } catch {
        data = {error: response.body};
      }
    }
    if (response.status < 200 || response.status >= 300) {
      const message = data && typeof data === 'object' && 'error' in data ?
          String((data as {error: unknown}).error) :
          `HTTP ${response.status}`;
      throw new ApiError(response.status, message);
    }
    return data as T;
  }


  protected async load_() {
    this.loading_ = true;
    this.error_ = '';
    try {
      const [config, presets, clis] = await Promise.all([
        this.request_<AgentConfig>('/agent/profiles'),
        this.request_<{presets: AgentProfile[]}>('/agent/presets')
            .catch(() => ({presets: [] as AgentProfile[]})),
        this.request_<{providers: CliStatus[]}>('/providers/auth')
            .catch(() => ({providers: [] as CliStatus[]})),
      ]);
      this.config_ = config;
      this.presets_ = presets.presets.length ? presets.presets :
                                               (config.presets || []);
      this.clis_ = clis.providers;
      this.connected_ = true;
    } catch (e) {
      this.connected_ = false;
      this.error_ = e instanceof Error ? e.message : String(e);
    } finally {
      this.loading_ = false;
    }
  }

  private async run_(action: () => Promise<AgentConfig|void>) {
    this.error_ = '';
    try {
      const result = await action();
      if (result && 'profiles' in result) {
        this.config_ = result;
      }
    } catch (e) {
      this.error_ = e instanceof Error ? e.message : String(e);
    }
  }

  protected onRetryClick_() {
    this.load_();
  }

  // Providers.

  protected profileTitle_(p: AgentProfileStatus): string {
    return p.label || p.id;
  }

  protected profileSubtitle_(p: AgentProfileStatus): string {
    const parts: string[] = [];
    if (p.model) {
      parts.push(p.model);
    }
    if (p.baseUrl) {
      try {
        parts.push(new URL(p.baseUrl).host);
      } catch {
        parts.push(p.baseUrl);
      }
    }
    if (p.kind === 'chatgpt') {
      parts.push(p.configured ? `Signed in${
                                    p.account ? ' as ' + p.account : ''}` :
                                'Not signed in');
    } else if (p.kind === 'openai-compatible') {
      parts.push(p.hasKey ? `Key saved ${p.keyHint || ''}`.trim() : 'No key');
    }
    return parts.join(' · ');
  }

  protected testResult_(id: string): string {
    return this.testResults_[id] || '';
  }

  protected isTestError_(id: string): boolean {
    return this.testResult_(id).startsWith('Failed');
  }

  protected onMoreClick_(e: Event) {
    const target = e.currentTarget as HTMLElement;
    this.menuProfileId_ = target.dataset['id'] || '';
    this.shadowRoot.querySelector<CrActionMenuElement>('#menu')!.showAt(
        target);
  }

  private closeMenu_(): string {
    this.shadowRoot.querySelector<CrActionMenuElement>('#menu')!.close();
    return this.menuProfileId_;
  }

  private profileById_(id: string): AgentProfileStatus|undefined {
    return this.config_?.profiles.find(p => p.id === id);
  }

  protected onMakeDefaultClick_() {
    const id = this.closeMenu_();
    this.run_(() => this.request_<AgentConfig>(
                  `/agent/profiles/${encodeURIComponent(id)}/default`,
                  {method: 'POST'}));
  }

  protected async onTestClick_() {
    const id = this.closeMenu_();
    this.testResults_ = {...this.testResults_, [id]: 'Testing…'};
    let message: string;
    try {
      const r = await this.request_<TestResult>(
          `/agent/profiles/${encodeURIComponent(id)}/test`,
          {method: 'POST', body: '{}'});
      message = r.ok ? `Connected · ${r.latencyMs} ms` :
                       `Failed: ${r.error || 'unknown error'}`;
    } catch (e) {
      message = `Failed: ${e instanceof Error ? e.message : String(e)}`;
    }
    this.testResults_ = {...this.testResults_, [id]: message};
  }

  protected onRemoveClick_() {
    const id = this.closeMenu_();
    this.run_(() => this.request_<AgentConfig>(
                  `/agent/profiles/${encodeURIComponent(id)}`,
                  {method: 'DELETE'}));
  }

  protected async onSignInClick_() {
    const id = this.closeMenu_();
    await this.run_(async () => {
      const r = await this.request_<{authorizeUrl: string}>(
          `/agent/profiles/${encodeURIComponent(id)}/login`, {method: 'POST'});
      if (r.authorizeUrl) {
        window.open(r.authorizeUrl, '_blank');
      }
    });
  }

  protected onSignOutClick_() {
    const id = this.closeMenu_();
    this.run_(() => this.request_<AgentConfig>(
                  `/agent/profiles/${encodeURIComponent(id)}/logout`,
                  {method: 'POST'}));
  }

  protected menuProfile_(): AgentProfileStatus|undefined {
    return this.profileById_(this.menuProfileId_);
  }

  // Add / edit dialog.

  protected addablePresets_(): AgentProfile[] {
    return this.presets_.filter(p => p.kind !== 'ripple');
  }

  protected onAddClick_() {
    const preset = this.addablePresets_()[0];
    if (!preset) {
      return;
    }
    this.draft_ = this.draftFromPreset_(preset);
  }

  private draftFromPreset_(preset: AgentProfile): ProviderDraft {
    const taken = new Set((this.config_?.profiles || []).map(p => p.id));
    let id = preset.id;
    for (let n = 2; taken.has(id); n++) {
      id = `${preset.id}-${n}`;
    }
    return {
      isNew: true,
      presetId: preset.id,
      profile: {...preset, id},
      hasKey: false,
      keyHint: '',
      apiKey: '',
      removeKey: false,
      models: [],
    };
  }

  protected onEditClick_() {
    const p = this.profileById_(this.closeMenu_());
    if (!p) {
      return;
    }
    const {default: _d, configured: _c, hasKey, keyHint, ...profile} = p;
    this.draft_ = {
      isNew: false,
      presetId: '',
      profile,
      hasKey,
      keyHint: keyHint || '',
      apiKey: '',
      removeKey: false,
      models: [],
    };
    this.loadModels_();
  }

  private async loadModels_() {
    const draft = this.draft_;
    if (!draft || draft.isNew || draft.profile.kind === 'chatgpt') {
      return;
    }
    try {
      const r = await this.request_<{models: string[]}>(`/agent/profiles/${
          encodeURIComponent(draft.profile.id)}/models`);
      if (this.draft_ === draft) {
        this.draft_ = {...draft, models: r.models || []};
      }
    } catch {
      // The model list is optional; the model can always be typed.
    }
  }

  protected onPresetChange_(e: Event) {
    const id = (e.target as HTMLSelectElement).value;
    const preset = this.presets_.find(p => p.id === id);
    if (preset) {
      this.draft_ = this.draftFromPreset_(preset);
    }
  }

  private updateProfile_(patch: Partial<AgentProfile>) {
    if (this.draft_) {
      this.draft_ = {
        ...this.draft_,
        profile: {...this.draft_.profile, ...patch},
      };
    }
  }

  protected onFieldInput_(e: Event) {
    const el = e.target as HTMLInputElement;
    const field = el.dataset['field'] as keyof AgentProfile;
    const value = el.value;
    if (field === 'contextWindow' || field === 'maxOutputTokens' ||
        field === 'temperature') {
      this.updateProfile_(
          {[field]: value.trim() === '' ? undefined : Number(value)});
    } else {
      this.updateProfile_({[field]: value});
    }
  }

  protected onFieldChange_(e: Event) {
    this.onFieldInput_(e);
  }

  protected onModelChange_(e: Event) {
    const value = (e.target as HTMLSelectElement).value;
    if (value) {
      this.updateProfile_({model: value});
    }
  }

  protected onKeyInput_(e: Event) {
    if (this.draft_) {
      this.draft_ = {
        ...this.draft_,
        apiKey: (e.target as HTMLInputElement).value,
        removeKey: false,
      };
    }
  }

  protected onRemoveKeyClick_() {
    if (this.draft_) {
      this.draft_ = {...this.draft_, apiKey: '', removeKey: true};
    }
  }

  protected canSave_(): boolean {
    const d = this.draft_;
    if (!d || this.saving_) {
      return false;
    }
    if (d.profile.kind === 'openai-compatible') {
      return !!d.profile.baseUrl?.trim() && !!d.profile.model?.trim();
    }
    return true;
  }

  protected onCancelClick_() {
    this.draft_ = null;
  }

  protected onDialogCancel_() {
    this.draft_ = null;
  }

  protected async onSaveClick_() {
    const d = this.draft_;
    if (!d || !this.canSave_()) {
      return;
    }
    this.saving_ = true;
    const apiKey = d.apiKey.trim();
    await this.run_(() => {
      if (d.isNew) {
        const body: Record<string, unknown> = {...d.profile};
        if (apiKey) {
          body['apiKey'] = apiKey;
        }
        return this.request_<AgentConfig>(
            '/agent/profiles', {method: 'POST', body: JSON.stringify(body)});
      }
      const {id, ...patch} = d.profile;
      const body: Record<string, unknown> = {...patch};
      if (d.removeKey) {
        body['apiKey'] = '';
      } else if (apiKey) {
        body['apiKey'] = apiKey;
      }
      if (patch.temperature === undefined) {
        body['clearTemperature'] = true;
      }
      return this.request_<AgentConfig>(
          `/agent/profiles/${encodeURIComponent(id)}`,
          {method: 'PATCH', body: JSON.stringify(body)});
    });
    this.saving_ = false;
    if (!this.error_) {
      this.draft_ = null;
    }
  }

  // Agent behaviour.

  private patchSettings_(patch: Record<string, unknown>) {
    this.run_(() => this.request_<AgentConfig>('/agent/settings', {
      method: 'PATCH',
      body: JSON.stringify(patch),
    }));
  }

  protected onApprovalChange_(e: Event) {
    this.patchSettings_({approval: (e.target as HTMLSelectElement).value});
  }

  protected onMaxStepsChange_(e: Event) {
    const n = Number((e.target as HTMLInputElement).value);
    if (Number.isInteger(n) && n > 0) {
      this.patchSettings_({maxSteps: n});
    }
  }

  protected onWebFetchChange_(e: Event) {
    this.patchSettings_(
        {webFetchEnabled: (e.target as HTMLInputElement).checked});
  }

  protected onParallelToolsChange_(e: Event) {
    this.patchSettings_({parallelTools: (e.target as HTMLInputElement).checked});
  }

  protected onInstructionsChange_(e: Event) {
    const value = (e.target as HTMLTextAreaElement).value;
    if (value !== (this.config_?.customInstructions || '')) {
      this.patchSettings_({customInstructions: value});
    }
  }

  // Template helpers (templates may not hold logic).

  protected showConfig_(): boolean {
    return !this.loading_ && this.connected_ && !!this.config_;
  }

  protected showDisconnected_(): boolean {
    return !this.loading_ && !this.connected_;
  }

  protected cfg_(): AgentConfig {
    return this.config_ || EMPTY_CONFIG;
  }

  protected d_(): ProviderDraft {
    return this.draft_ || EMPTY_DRAFT;
  }

  protected isDraftCompat_(): boolean {
    return this.d_().profile.kind === 'openai-compatible';
  }

  protected isDraftChatGpt_(): boolean {
    return this.d_().profile.kind === 'chatgpt';
  }

  protected showSavedKey_(): boolean {
    return this.d_().hasKey && !this.d_().removeKey;
  }

  protected dialogTitle_(): string {
    return this.d_().isNew ? 'Add model provider' : 'Edit model provider';
  }

  protected keyPlaceholder_(): string {
    return this.showSavedKey_() ?
        `Saved ${this.d_().keyHint} · leave empty to keep it` :
        'Not needed for local servers like Ollama';
  }

  protected effortLabel_(effort: string): string {
    return effort ? effort.charAt(0).toUpperCase() + effort.slice(1) :
                    'Default';
  }

  protected numberField_(value: number|undefined): string {
    return value === undefined ? '' : String(value);
  }

  protected testClass_(id: string): string {
    return this.isTestError_(id) ? 'secondary error' : 'secondary';
  }

  protected canMakeDefault_(): boolean {
    const p = this.menuProfile_();
    return !!p && !p.default;
  }

  protected isMenuChatGpt_(): boolean {
    return this.menuProfile_()?.kind === 'chatgpt';
  }

  protected canEditMenu_(): boolean {
    const p = this.menuProfile_();
    return !!p && p.kind !== 'ripple';
  }

  protected signInOutLabel_(): string {
    return this.menuProfile_()?.configured ? 'Sign out' : 'Sign in';
  }

  protected onSignInOutClick_() {
    if (this.menuProfile_()?.configured) {
      this.onSignOutClick_();
    } else {
      this.onSignInClick_();
    }
  }

  // Coding CLIs.

  protected cliName_(c: CliStatus): string {
    return CLI_NAMES[c.provider] || c.provider;
  }

  protected cliStatus_(c: CliStatus): string {
    if (!c.installed) {
      return 'Not installed';
    }
    return c.authenticated ? 'Installed · signed in' :
                             'Installed · not signed in';
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-ripple-ai-page': SettingsRippleAiPageElement;
  }
}

customElements.define(
    SettingsRippleAiPageElement.is, SettingsRippleAiPageElement);
