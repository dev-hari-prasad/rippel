// Gabarito is the heading face. Bundled (inlined into the CSS) because
// chrome://setup can't load web fonts from the network.
import '@fontsource-variable/gabarito';
import { render } from 'preact';
import { bridge } from './bridge';
import Onboarding from './Onboarding';

// Entry for chrome://setup (built by `npm run build:onboarding`) and for the
// dev preview at http://127.0.0.1:4281/onboarding.html.
if (!bridge.native) document.body.classList.add('ob-preview');

render(<Onboarding />, document.getElementById('root')!);

// Dev preview only: a bar to compare design options (stripped from the build).

