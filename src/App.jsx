import { useState, useEffect } from 'react';
import './App.css';

// SVG Icons
const BottleIcon = () => (
  <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.5" strokeLinecap="round" strokeLinejoin="round">
    <path d="M7 6v14a2 2 0 0 0 2 2h6a2 2 0 0 0 2-2V6" />
    <path d="M9 2h6v4H9z" />
    <path d="M12 12v6" />
    <path d="M9 15h6" />
  </svg>
);

const CheckIcon = () => (
  <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round">
    <path d="M22 11.08V12a10 10 0 1 1-5.93-9.14" />
    <polyline points="22 4 12 14.01 9 11.01" />
  </svg>
);

const SpinnerIcon = () => (
  <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round">
    <path d="M21 12a9 9 0 1 1-6.219-8.56" />
  </svg>
);

function App() {
  // states: 'idle', 'detected', 'processing'
  const [status, setStatus] = useState('idle');
  const [uid, setUid] = useState(null);
  const [wsConnected, setWsConnected] = useState(false);

  useEffect(() => {
    // Replace this with your ESP32's actual IP address when deploying
    const ESP32_IP = '192.168.1.55';
    let ws;

    const connectWebSocket = () => {
      ws = new WebSocket(`ws://${ESP32_IP}:81`);

      ws.onopen = () => {
        console.log('Connected to ESP32 WebSocket');
        setWsConnected(true);
      };

      ws.onmessage = (event) => {
        try {
          const data = JSON.parse(event.data);

          if (data.status) {
            setStatus(data.status);

            if (data.status === 'detected' && data.uid) {
              setUid(data.uid);
              // Auto-reset UI after 3 seconds, assuming ESP32 softReset
              setTimeout(() => {
                setStatus('idle');
                setUid(null);
              }, 3000);
            } else if (data.status === 'processing') {
              setUid(null);
              // It will stay in processing until ESP32 sends 'idle' after initSystem
            }
          }
        } catch (e) {
          console.error("Failed to parse WebSocket message", e);
        }
      };

      ws.onclose = () => {
        console.log('Disconnected from ESP32 WebSocket. Reconnecting...');
        setWsConnected(false);
        setTimeout(connectWebSocket, 3000); // Try to reconnect
      };

      ws.onerror = (error) => {
        console.error('WebSocket Error:', error);
        ws.close();
      };
    };

    // Uncomment this to enable real WebSocket connection
    connectWebSocket();

    return () => {
      if (ws) ws.close();
    };
  }, []);

  // Helper for mock UI testing
  const setMockState = (newState) => {
    setStatus(newState);
    if (newState === 'detected') setUid('04 82 A3 12 5B');
    else setUid(null);
  };

  return (
    <div className={`app-container ${status}`}>
      {/* Background glowing orbs */}
      <div className="orb orb-1"></div>
      <div className="orb orb-2"></div>

      <div className={`glass-card ${status}`}>
        <div className={`icon-container ${status}`}>
          {status === 'idle' && <BottleIcon />}
          {status === 'detected' && <CheckIcon />}
          {status === 'processing' && <SpinnerIcon />}
        </div>

        <div className="text-content">
          <h1 className={`status-title ${status}`}>
            {status === 'idle' && 'Place Bottle'}
            {status === 'detected' && 'Bottle Detected'}
            {status === 'processing' && 'Processing'}
          </h1>

          <p className="status-subtitle">
            {status === 'idle' && 'Waiting for RFID tag...'}
            {status === 'detected' && 'Authentication successful'}
            {status === 'processing' && 'Resetting hardware, please wait...'}
          </p>

          {status === 'detected' && uid && (
            <div className="uid-badge">UID: {uid}</div>
          )}
        </div>
      </div>

      {/* Debug Panel - Remove in production */}
      <div className="debug-panel">
        <div>WS: {wsConnected ? '🟢' : '🔴'}</div>
        <button className="debug-btn" onClick={() => setMockState('idle')}>Idle</button>
        <button className="debug-btn" onClick={() => setMockState('detected')}>Detect</button>
        <button className="debug-btn" onClick={() => setMockState('processing')}>Process</button>
      </div>
    </div>
  );
}

export default App;
