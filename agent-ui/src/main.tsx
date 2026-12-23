import { render } from 'preact';
import { useEffect, useState } from 'preact/hooks';
import App from './App';
import NewTab from './ntp/NewTab';
import './styles.css';

// Ripple loads this page as the New Tab page. With no hash it is the New Tab;
// #agent (or #thread=<id>) opens the full Agents app.
function Root() {
  const read = () => window.location.hash.slice(1);
  const [hash, setHash] = useState(read);
  useEffect(() => {
    const onHash = () => setHash(read());
    window.addEventListener('hashchange', onHash);
    return () => window.removeEventListener('hashchange', onHash);
  }, []);
  const isAgent = hash === 'agent' || hash.startsWith('thread=');
  useEffect(() => {
    document.title = isAgent ? 'Agents' : 'New Tab';
  }, [isAgent]);
  return isAgent ? <App /> : <NewTab />;
}

render(<Root />, document.getElementById('root')!);
