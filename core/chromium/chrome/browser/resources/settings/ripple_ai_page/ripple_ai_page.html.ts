// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {SettingsRippleAiPageElement} from './ripple_ai_page.js';

export function getHtml(this: SettingsRippleAiPageElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<settings-section page-title="AI" class="cr-centered-card-container">
  ${this.loading_ ? html`
    <div class="cr-row first">
      <div class="flex cr-padded-text secondary">Loading…</div>
    </div>` : ''}

  ${this.showDisconnected_() ? html`
    <div class="cr-row first">
      <div class="flex cr-padded-text">
        <div>AI settings couldn't load</div>
        ${this.error_ ? html`
          <div class="secondary error">${this.error_}</div>` : ''}
      </div>
      <div class="separator"></div>
      <cr-button @click="${this.onRetryClick_}">Try again</cr-button>
    </div>` : ''}

  ${this.showConfig_() ? html`
    <div class="cr-row first">
      <h2 class="flex">Model providers</h2>
      <cr-button @click="${this.onAddClick_}">Add</cr-button>
    </div>
    ${this.cfg_().profiles.map(p => html`
      <div class="cr-row">
        <div class="flex cr-padded-text row-text">
          <div>${this.profileTitle_(p)}</div>
          <div class="secondary">${this.profileSubtitle_(p)}</div>
          ${this.testResult_(p.id) ? html`
            <div class="${this.testClass_(p.id)}">
              ${this.testResult_(p.id)}
            </div>` : ''}
        </div>
        ${p.default ? html`<span class="default-label">Default</span>` : ''}
        <cr-icon-button class="icon-more-vert" data-id="${p.id}"
            title="More actions for ${this.profileTitle_(p)}"
            @click="${this.onMoreClick_}">
        </cr-icon-button>
      </div>`)}
    ${this.error_ && !this.draft_ ? html`
      <div class="cr-row">
        <div class="flex cr-padded-text secondary error">${this.error_}</div>
      </div>` : ''}

    <div class="cr-row subheading">
      <h2>Agent</h2>
    </div>
    <div class="cr-row">
      <div class="flex cr-padded-text" id="approvalLabel">
        <div>Permissions</div>
        <div class="secondary">What the agent may do without asking you</div>
      </div>
      <select class="md-select" aria-labelledby="approvalLabel"
          @change="${this.onApprovalChange_}">
        ${this.approvalOptions_.map(o => html`
          <option value="${o.value}"
              ?selected="${o.value === (this.cfg_().approval || 'ask-exec')}">
            ${o.label}
          </option>`)}
      </select>
    </div>
    <div class="cr-row">
      <div class="flex cr-padded-text" id="maxStepsLabel">
        <div>Steps per task</div>
        <div class="secondary">
          The agent stops and reports back after this many tool calls
        </div>
      </div>
      <cr-input type="number" min="1" aria-labelledby="maxStepsLabel"
          .value="${this.numberField_(this.cfg_().maxSteps)}"
          @change="${this.onMaxStepsChange_}">
      </cr-input>
    </div>
    <div class="cr-row">
      <div class="flex cr-padded-text" id="webFetchLabel">
        <div>Read web pages without opening a tab</div>
        <div class="secondary">
          Lets the agent fetch public pages to research a task
        </div>
      </div>
      <cr-toggle aria-labelledby="webFetchLabel"
          ?checked="${this.cfg_().webFetchEnabled}"
          @change="${this.onWebFetchChange_}">
      </cr-toggle>
    </div>
    <div class="cr-row">
      <div class="flex cr-padded-text" id="parallelLabel">
        <div>Run read-only tools in parallel</div>
        <div class="secondary">Faster when the agent reads several files</div>
      </div>
      <cr-toggle aria-labelledby="parallelLabel"
          ?checked="${this.cfg_().parallelTools}"
          @change="${this.onParallelToolsChange_}">
      </cr-toggle>
    </div>
    <div class="cr-row">
      <div class="flex cr-padded-text">
        <div>Custom instructions</div>
        <div class="secondary">Added to every agent conversation</div>
      </div>
    </div>
    <div id="instructions">
      <cr-textarea rows="3" autogrow
          placeholder="For example: answer briefly and prefer TypeScript"
          .value="${this.cfg_().customInstructions}"
          @change="${this.onInstructionsChange_}">
      </cr-textarea>
    </div>

    ${this.clis_.length ? html`
      <div class="cr-row subheading">
        <h2>Coding agents</h2>
      </div>
      ${this.clis_.map(c => html`
        <div class="cr-row">
          <div class="flex cr-padded-text">
            <div>${this.cliName_(c)}</div>
            <div class="secondary">${this.cliStatus_(c)}</div>
          </div>
        </div>`)}` : ''}

    <div class="cr-row">
      <div class="flex cr-padded-text secondary">
        API keys are kept in the macOS Keychain and are only sent to the
        provider you choose.
      </div>
    </div>
  ` : ''}
</settings-section>

<cr-action-menu id="menu">
  <button class="dropdown-item" @click="${this.onTestClick_}">
    Test connection
  </button>
  ${this.canMakeDefault_() ? html`
    <button class="dropdown-item" @click="${this.onMakeDefaultClick_}">
      Make default
    </button>` : ''}
  ${this.isMenuChatGpt_() ? html`
    <button class="dropdown-item" @click="${this.onSignInOutClick_}">
      ${this.signInOutLabel_()}
    </button>` : ''}
  ${this.canEditMenu_() ? html`
    <button class="dropdown-item" @click="${this.onEditClick_}">Edit</button>
    <button class="dropdown-item" @click="${this.onRemoveClick_}">
      Remove
    </button>` : ''}
</cr-action-menu>

${this.draft_ ? html`
  <cr-dialog show-on-attach @cancel="${this.onDialogCancel_}">
    <div slot="title">${this.dialogTitle_()}</div>
    <div slot="body">
      ${this.d_().isNew ? html`
        <label>
          <span class="field-label">Provider</span>
          <select class="md-select" @change="${this.onPresetChange_}">
            ${this.addablePresets_().map(preset => html`
              <option value="${preset.id}"
                  ?selected="${preset.id === this.d_().presetId}">
                ${preset.label || preset.id}
              </option>`)}
          </select>
        </label>` : ''}
      <cr-input label="Name" data-field="label"
          .value="${this.d_().profile.label || ''}"
          @input="${this.onFieldInput_}" spellcheck="false">
      </cr-input>
      ${this.isDraftChatGpt_() ? html`
        <div class="secondary">
          Uses your ChatGPT plan. Sign in from the provider's menu after
          saving.
        </div>` : html`
        <cr-input label="Base URL" data-field="baseUrl"
            .value="${this.d_().profile.baseUrl || ''}"
            placeholder="https://api.openai.com/v1" spellcheck="false"
            @input="${this.onFieldInput_}">
        </cr-input>`}
      ${this.isDraftCompat_() ? html`
        <div>
          <cr-input label="API key" type="password" .value="${this.d_().apiKey}"
              placeholder="${this.keyPlaceholder_()}" autocomplete="off"
              spellcheck="false" @input="${this.onKeyInput_}">
          </cr-input>
          ${this.showSavedKey_() ? html`
            <div class="key-note secondary">
              Stored in the macOS Keychain.
              <cr-button class="tertiary" @click="${this.onRemoveKeyClick_}">
                Remove key
              </cr-button>
            </div>` : ''}
          ${this.d_().removeKey ? html`
            <div class="secondary">The saved key will be removed.</div>` :
            ''}
        </div>` : ''}
      <div class="field-row">
        <cr-input label="Model" data-field="model"
            .value="${this.d_().profile.model || ''}" placeholder="gpt-5.5"
            spellcheck="false" @input="${this.onFieldInput_}">
        </cr-input>
        ${this.d_().models.length ? html`
          <label>
            <span class="field-label">Available models</span>
            <select class="md-select" @change="${this.onModelChange_}">
              <option value="">Choose…</option>
              ${this.d_().models.map(m => html`
                <option value="${m}" ?selected="${m === this.d_().profile.model}">
                  ${m}
                </option>`)}
            </select>
          </label>` : ''}
      </div>
      <div class="field-row">
        ${!this.isDraftChatGpt_() ? html`
          <label>
            <span class="field-label">API format</span>
            <select class="md-select" data-field="wire"
                @change="${this.onFieldChange_}">
              <option value="chat"
                  ?selected="${this.d_().profile.wire !== 'responses'}">
                Chat Completions
              </option>
              <option value="responses"
                  ?selected="${this.d_().profile.wire === 'responses'}">
                Responses
              </option>
            </select>
          </label>` : ''}
        <label>
          <span class="field-label">Reasoning effort</span>
          <select class="md-select" data-field="reasoningEffort"
              @change="${this.onFieldChange_}">
            ${this.effortOptions_.map(effort => html`
              <option value="${effort}"
                  ?selected="${effort === (this.d_().profile.reasoningEffort || '')}">
                ${this.effortLabel_(effort)}
              </option>`)}
          </select>
        </label>
      </div>
      <div class="field-row">
        <cr-input label="Context window" type="number"
            data-field="contextWindow" placeholder="Auto"
            .value="${this.numberField_(this.d_().profile.contextWindow)}"
            @input="${this.onFieldInput_}">
        </cr-input>
        <cr-input label="Max output tokens" type="number"
            data-field="maxOutputTokens" placeholder="Auto"
            .value="${this.numberField_(this.d_().profile.maxOutputTokens)}"
            @input="${this.onFieldInput_}">
        </cr-input>
        <cr-input label="Temperature" type="number" data-field="temperature"
            placeholder="Default"
            .value="${this.numberField_(this.d_().profile.temperature)}"
            @input="${this.onFieldInput_}">
        </cr-input>
      </div>
      ${this.error_ ? html`
        <div class="secondary error">${this.error_}</div>` : ''}
    </div>
    <div slot="button-container">
      <cr-button class="cancel-button" @click="${this.onCancelClick_}">
        Cancel
      </cr-button>
      <cr-button class="action-button" ?disabled="${!this.canSave_()}"
          @click="${this.onSaveClick_}">
        Save
      </cr-button>
    </div>
  </cr-dialog>` : ''}
<!--_html_template_end_-->`;
  // clang-format on
}
