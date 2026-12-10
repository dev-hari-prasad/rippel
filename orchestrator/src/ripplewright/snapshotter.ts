export interface RawAxNode {
  nodeId: string;
  ignored?: boolean;
  role?: { type: string; value?: string };
  name?: { type: string; value?: string };
  value?: { type: string; value?: string };
  description?: { type: string; value?: string };
  properties?: Array<{ name: string; value: { type: string; value?: unknown } }>;
  childIds?: string[];
  backendDOMNodeId?: number;
}

export interface SnapshotDomMeta {
  backendDOMNodeId: number;
  tagName: string;
  inputType?: string;
  clickable?: boolean;
  bounds?: { x: number; y: number; width: number; height: number };
}

export interface WebMcpToolSummary {
  name: string;
  description?: string;
}

export interface SnapshotRefEntry {
  ref: string;
  frameId: string;
  generation: number;
  backendDOMNodeId?: number;
  role: string;
  name: string;
  tagName?: string;
  inputType?: string;
  bounds?: { x: number; y: number; width: number; height: number };
}

export interface CompactSnapshot {
  generation: number;
  url: string;
  title: string;
  text: string;
  refs: Map<string, SnapshotRefEntry>;
  webMcpTools: WebMcpToolSummary[];
}

const INTERACTIVE_ROLES = new Set([
  'button',
  'link',
  'textbox',
  'searchbox',
  'combobox',
  'checkbox',
  'radio',
  'switch',
  'menuitem',
  'tab',
  'option',
  'slider',
  'spinbutton',
]);

const STRUCTURAL_WRAPPER_ROLES = new Set([
  'generic',
  'none',
  'presentation',
  'InlineTextBox',
  'StaticText',
]);

function getProp(node: RawAxNode, propName: string): unknown {
  return node.properties?.find((p) => p.name === propName)?.value?.value;
}

/**
 * Builds an Aside-style compact accessibility + DOM hit-test snapshot:
 * - Collapses empty generic/none wrappers
 * - Elevates clickable divs/spans to interactive refs
 * - Attaches `focused`, `iframe` ID, and WebMCP tools if present
 * - Tags generation-scoped virtual refs (`f0:e1`, `f1:e4`)
 * - Redacts password inputs to "••••••"
 */
export function buildCompactSnapshot(params: {
  generation: number;
  url: string;
  title: string;
  frames: Array<{
    frameId: string;
    nodes: RawAxNode[];
    domMeta?: Map<number, SnapshotDomMeta>;
  }>;
  webMcpTools?: WebMcpToolSummary[];
}): CompactSnapshot {
  const refs = new Map<string, SnapshotRefEntry>();
  const lines: string[] = [
    `[Snapshot gen=${params.generation}] ${params.title || '(untitled)'} — ${params.url}`,
  ];

  if (params.webMcpTools && params.webMcpTools.length > 0) {
    lines.push(
      `[WebMCP tools]: ${params.webMcpTools.map((t) => t.name).join(', ')}`,
    );
  }

  for (const frame of params.frames) {
    const byId = new Map<string, RawAxNode>(
      frame.nodes.map((n) => [n.nodeId, n]),
    );
    const root = frame.nodes[0];
    if (!root) continue;

    let elemCounter = 1;
    if (frame.frameId !== 'f0') {
      lines.push(`iframe[${frame.frameId}]:`);
    }

    const visit = (nodeId: string, depth: number): void => {
      const node = byId.get(nodeId);
      if (!node || node.ignored) return;

      const rawRole = node.role?.value ?? 'generic';
      const name = (node.name?.value ?? '').trim();
      const dom =
        node.backendDOMNodeId !== undefined
          ? frame.domMeta?.get(node.backendDOMNodeId)
          : undefined;

      const isClickableDiv =
        (rawRole === 'generic' || rawRole === 'none') && Boolean(dom?.clickable);
      const effectiveRole = isClickableDiv ? 'button' : rawRole;
      const isInteractive = INTERACTIVE_ROLES.has(effectiveRole);
      const isFocused = Boolean(getProp(node, 'focused'));
      const isPassword =
        dom?.inputType?.toLowerCase() === 'password' ||
        Boolean(getProp(node, 'protected'));

      const shouldEmit =
        isInteractive ||
        isFocused ||
        effectiveRole === 'heading' ||
        (!STRUCTURAL_WRAPPER_ROLES.has(effectiveRole) && name.length > 0);

      if (shouldEmit) {
        const indent = '  '.repeat(Math.min(depth, 6));
        let refPrefix = '';
        if (isInteractive || dom?.clickable) {
          const ref = `${frame.frameId}:e${elemCounter++}`;
          refPrefix = `[${ref}] `;
          refs.set(ref, {
            ref,
            frameId: frame.frameId,
            generation: params.generation,
            backendDOMNodeId: node.backendDOMNodeId,
            role: effectiveRole,
            name,
            tagName: dom?.tagName,
            inputType: dom?.inputType,
            bounds: dom?.bounds,
          });
        }

        const attrs: string[] = [];
        if (isFocused) attrs.push('focused');
        if (dom?.inputType) attrs.push(`type=${dom.inputType}`);

        let valText = '';
        if (node.value?.value !== undefined && node.value.value !== '') {
          valText = isPassword
            ? ' value="••••••"'
            : ` value=${JSON.stringify(node.value.value)}`;
        } else if (isPassword) {
          valText = ' value="••••••"';
        }

        const attrStr = attrs.length > 0 ? ` {${attrs.join(', ')}}` : '';
        const nameStr = name ? ` ${JSON.stringify(name)}` : '';
        lines.push(
          `${indent}${refPrefix}${effectiveRole}${nameStr}${valText}${attrStr}`,
        );
      }

      for (const childId of node.childIds ?? []) {
        visit(childId, shouldEmit ? depth + 1 : depth);
      }
    };

    visit(root.nodeId, frame.frameId === 'f0' ? 0 : 1);
  }

  return {
    generation: params.generation,
    url: params.url,
    title: params.title,
    text: lines.join('\n'),
    refs,
    webMcpTools: params.webMcpTools ?? [],
  };
}
