// Login.jsx
import { useState } from "react";
import { loginUser } from "../services/api";
import "../styles/Login.css";

export default function Login({ onLoginSuccess }) {
  const [username, setUsername] = useState("");
  const [password, setPassword] = useState("");
  const [error, setError] = useState("");
  const [loading, setLoading] = useState(false);

  const handleSubmit = async (e) => {
    e.preventDefault();
    setError("");
    setLoading(true);

    const result = await loginUser(username, password);

    if (result.success) {
      onLoginSuccess(result.role, result.token);
    } else {
      setError(result.message || "Usuario o contraseña incorrectos");
    }

    setLoading(false);
  };

  return (
    <div className="login-page">
      <div className="login-wrapper">
        <div className="login-container">
          <h2 className="login-title">USAC LINUX LOGIN</h2>

          <form onSubmit={handleSubmit} className="login-form">
            {/* Username */}
            <div className="input-group">
              <div className="input-icon left">
                <svg viewBox="0 0 24 24">
                  <circle cx="12" cy="7" r="4" fill="none" stroke="white" strokeWidth="2" />
                  <path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2" fill="none" stroke="white" strokeWidth="2" />
                </svg>
              </div>
              <input
                type="text"
                placeholder="Username"
                value={username}
                onChange={(e) => setUsername(e.target.value)}
                required
              />
            </div>

            {/* Password - CORREGIDO: ícono después del input */}
            <div className="input-group">
              <input
                type="password"
                placeholder="Password"
                value={password}
                onChange={(e) => setPassword(e.target.value)}
                required
              />
              <div className="input-icon right">
                <svg viewBox="0 0 24 24">
                  <rect x="3" y="11" width="18" height="11" rx="2" ry="2" fill="none" stroke="white" strokeWidth="2" />
                  <path d="M7 11V7a5 5 0 0 1 10 0v4" fill="none" stroke="white" strokeWidth="2" />
                </svg>
              </div>
            </div>

            <button type="submit" disabled={loading}>
              {loading ? "Iniciando..." : "LOGIN"}
            </button>
          </form>

          {error && <p className="login-error">{error}</p>}
        </div>
      </div>
    </div>
  );
}