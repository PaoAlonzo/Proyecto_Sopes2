import { useState, useEffect } from "react";
import { restoreSession, getUserRole } from "./services/api";
import Login from "./components/Login";
import ScreenViewer from "./components/ScreenViewer";

function App() {
  const [role, setRole] = useState(null);
  const [isLoading, setIsLoading] = useState(true);

  useEffect(() => {
    // Intentar restaurar sesión al cargar
    if (restoreSession()) {
      const savedRole = getUserRole();
      setRole(savedRole);
    }
    setIsLoading(false);
  }, []);

  const handleLoginSuccess = (userRole, token) => {
    setRole(userRole);
  };

  const handleLogout = () => {
    setRole(null);
  };

  if (isLoading) {
    return (
      <div style={{
        display: 'flex',
        justifyContent: 'center',
        alignItems: 'center',
        height: '100vh'
      }}>
        <p>Cargando...</p>
      </div>
    );
  }

  if (!role) {
    return <Login onLoginSuccess={handleLoginSuccess} />;
  }

  return <ScreenViewer />;
}

export default App;
