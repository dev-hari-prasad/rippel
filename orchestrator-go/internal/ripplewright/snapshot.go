package ripplewright

import (
	"strings"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
)

// AXValue is a CDP Accessibility value ({type, value}).
type AXValue struct {
	Type  string `json:"type"`
	Value any    `json:"value,omitempty"`
}

// AXProperty is a named AX property.
type AXProperty struct {
	Name  string  `json:"name"`
	Value AXValue `json:"value"`
}

// RawAXNode is a node of Accessibility.getFullAXTree.
type RawAXNode struct {
	NodeID           string       `json:"nodeId"`
	Ignored          bool         `json:"ignored,omitempty"`
	Role             *AXValue     `json:"role,omitempty"`
	Name             *AXValue     `json:"name,omitempty"`
	Value            *AXValue     `json:"value,omitempty"`
	Description      *AXValue     `json:"description,omitempty"`
	Properties       []AXProperty `json:"properties,omitempty"`
	ChildIDs         []string     `json:"childIds,omitempty"`
	BackendDOMNodeID *int         `json:"backendDOMNodeId,omitempty"`
}

// Bounds is a layout rectangle.
type Bounds struct {
	X      float64 `json:"x"`
	Y      float64 `json:"y"`
	Width  float64 `json:"width"`
	Height float64 `json:"height"`
}

// DOMMeta is per-backend-node data from DOMSnapshot.captureSnapshot.
type DOMMeta struct {
	BackendDOMNodeID int     `json:"backendDOMNodeId"`
	TagName          string  `json:"tagName"`
	InputType        string  `json:"inputType,omitempty"`
	Clickable        bool    `json:"clickable,omitempty"`
	Bounds           *Bounds `json:"bounds,omitempty"`
}

// WebMCPTool is a tool advertised via navigator.modelContext.
type WebMCPTool struct {
	Name        string `json:"name"`
	Description string `json:"description,omitempty"`
}

// RefEntry is a generation-scoped virtual ref like "f0:e1".
type RefEntry struct {
	Ref              string  `json:"ref"`
	FrameID          string  `json:"frameId"`
	Generation       int     `json:"generation"`
	BackendDOMNodeID *int    `json:"backendDOMNodeId,omitempty"`
	Role             string  `json:"role"`
	Name             string  `json:"name"`
	TagName          string  `json:"tagName,omitempty"`
	InputType        string  `json:"inputType,omitempty"`
	Bounds           *Bounds `json:"bounds,omitempty"`
}

// Snapshot is a compact AX + DOM snapshot.
type Snapshot struct {
	Generation  int          `json:"generation"`
	URL         string       `json:"url"`
	Title       string       `json:"title"`
	Text        string       `json:"text"`
	WebMCPTools []WebMCPTool `json:"webMcpTools"`
	refOrder    []string
	refs        map[string]RefEntry
}

// Ref returns a ref entry by id.
func (s *Snapshot) Ref(id string) (RefEntry, bool) {
	e, ok := s.refs[id]
	return e, ok
}

// Refs returns refs in emission order.
func (s *Snapshot) Refs() []RefEntry {
	out := make([]RefEntry, 0, len(s.refOrder))
	for _, id := range s.refOrder {
		out = append(out, s.refs[id])
	}
	return out
}

// FrameInput is one frame's raw capture.
type FrameInput struct {
	FrameID string
	Nodes   []RawAXNode
	DOMMeta map[int]DOMMeta
}

// BuildParams are the inputs of BuildSnapshot.
type BuildParams struct {
	Generation  int
	URL         string
	Title       string
	Frames      []FrameInput
	WebMCPTools []WebMCPTool
}

var interactiveRoles = map[string]bool{
	"button": true, "link": true, "textbox": true, "searchbox": true, "combobox": true,
	"checkbox": true, "radio": true, "switch": true, "menuitem": true, "tab": true,
	"option": true, "slider": true, "spinbutton": true,
}

var structuralRoles = map[string]bool{
	"generic": true, "none": true, "presentation": true, "InlineTextBox": true, "StaticText": true,
}

func getProp(n *RawAXNode, name string) any {
	for _, p := range n.Properties {
		if p.Name == name {
			return p.Value.Value
		}
	}
	return nil
}

func axString(v *AXValue) (string, bool) {
	if v == nil || v.Value == nil {
		return "", false
	}
	s, ok := v.Value.(string)
	if ok {
		return s, true
	}
	return jsutil.Stringify(v.Value), true
}

// BuildSnapshot renders an Aside-style compact snapshot:
//   - collapses empty generic/none wrappers
//   - elevates clickable divs/spans to interactive "button" refs
//   - marks focused nodes and input types, lists WebMCP tools
//   - tags generation-scoped refs per frame (f0:e1, f1:e1, …)
//   - redacts password values to "••••••" (never emits the plaintext)
func BuildSnapshot(p BuildParams) *Snapshot {
	snap := &Snapshot{
		Generation:  p.Generation,
		URL:         p.URL,
		Title:       p.Title,
		WebMCPTools: p.WebMCPTools,
		refs:        map[string]RefEntry{},
	}
	if snap.WebMCPTools == nil {
		snap.WebMCPTools = []WebMCPTool{}
	}
	title := p.Title
	if title == "" {
		title = "(untitled)"
	}
	lines := []string{"[Snapshot gen=" + itoa(p.Generation) + "] " + title + " — " + p.URL}
	if len(p.WebMCPTools) > 0 {
		names := make([]string, len(p.WebMCPTools))
		for i, t := range p.WebMCPTools {
			names[i] = t.Name
		}
		lines = append(lines, "[WebMCP tools]: "+strings.Join(names, ", "))
	}

	for _, frame := range p.Frames {
		if len(frame.Nodes) == 0 {
			continue
		}
		byID := make(map[string]*RawAXNode, len(frame.Nodes))
		for i := range frame.Nodes {
			byID[frame.Nodes[i].NodeID] = &frame.Nodes[i]
		}
		counter := 1
		if frame.FrameID != "f0" {
			lines = append(lines, "iframe["+frame.FrameID+"]:")
		}

		var visit func(id string, depth int)
		visit = func(id string, depth int) {
			node, ok := byID[id]
			if !ok || node.Ignored {
				return
			}
			rawRole := "generic"
			if s, ok := axString(node.Role); ok {
				rawRole = s
			}
			name, _ := axString(node.Name)
			name = strings.TrimSpace(name)
			var dom *DOMMeta
			if node.BackendDOMNodeID != nil && frame.DOMMeta != nil {
				if d, ok := frame.DOMMeta[*node.BackendDOMNodeID]; ok {
					dom = &d
				}
			}
			clickable := dom != nil && dom.Clickable
			role := rawRole
			if (rawRole == "generic" || rawRole == "none") && clickable {
				role = "button"
			}
			interactive := interactiveRoles[role]
			focused := jsutil.Truthy(getProp(node, "focused"))
			password := (dom != nil && strings.EqualFold(dom.InputType, "password")) ||
				jsutil.Truthy(getProp(node, "protected"))

			emit := interactive || focused || role == "heading" ||
				(!structuralRoles[role] && name != "")

			if emit {
				indent := strings.Repeat("  ", min(depth, 6))
				refPrefix := ""
				if interactive || clickable {
					ref := frame.FrameID + ":e" + itoa(counter)
					counter++
					refPrefix = "[" + ref + "] "
					e := RefEntry{
						Ref: ref, FrameID: frame.FrameID, Generation: p.Generation,
						BackendDOMNodeID: node.BackendDOMNodeID, Role: role, Name: name,
					}
					if dom != nil {
						e.TagName, e.InputType, e.Bounds = dom.TagName, dom.InputType, dom.Bounds
					}
					snap.refOrder = append(snap.refOrder, ref)
					snap.refs[ref] = e
				}
				var attrs []string
				if focused {
					attrs = append(attrs, "focused")
				}
				if dom != nil && dom.InputType != "" {
					attrs = append(attrs, "type="+dom.InputType)
				}
				valText := ""
				hasValue := node.Value != nil && node.Value.Value != nil && node.Value.Value != ""
				switch {
				case hasValue && password, !hasValue && password:
					valText = ` value="••••••"`
				case hasValue:
					valText = " value=" + jsutil.Stringify(node.Value.Value)
				}
				attrStr := ""
				if len(attrs) > 0 {
					attrStr = " {" + strings.Join(attrs, ", ") + "}"
				}
				nameStr := ""
				if name != "" {
					nameStr = " " + jsutil.Stringify(name)
				}
				lines = append(lines, indent+refPrefix+role+nameStr+valText+attrStr)
			}
			next := depth
			if emit {
				next = depth + 1
			}
			for _, child := range node.ChildIDs {
				visit(child, next)
			}
		}
		startDepth := 1
		if frame.FrameID == "f0" {
			startDepth = 0
		}
		visit(frame.Nodes[0].NodeID, startDepth)
	}
	snap.Text = strings.Join(lines, "\n")
	return snap
}
