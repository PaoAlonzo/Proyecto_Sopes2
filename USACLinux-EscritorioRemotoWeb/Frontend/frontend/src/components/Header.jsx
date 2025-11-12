// Header.jsx
import { logoutUser } from "../services/api";
import "../styles/Header.css";

export default function Header({ role, onLogout }) {
    const handleLogout = () => {
        logoutUser();
        onLogout();
    };

    const isControl = role === "remote_control";

    return (
        <header className="app-header">
            <div className="header-left">
                <h1>
                    <svg className="icon-desktop" viewBox="0 0 24 24" fill="white">
                        <path d="M21 2H3c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h7v2H8v2h8v-2h-2v-2h7c1.1 0 2-.9 2-2V4c0-1.1-.9-2-2-2zM19 16H5V5h14v11z" />
                    </svg>
                    USAC Linux Escritorio Remoto
                </h1>
            </div>

            <div className="header-right">
                <span className={`role-badge ${isControl ? 'control' : 'view'}`}>
                    <svg className="icon-badge" viewBox="0 0 24 24" fill="white">
                        <path d="M12 2C6.48 2 2 6.48 2 12s4.48 10 10 10 10-4.48 10-10S17.52 2 12 2zm-2 15l-5-5 1.41-1.41L10 14.17l7.59-7.59L19 8l-9 9z" />
                    </svg>
                    {isControl ? "Control Total" : "Solo Visualización"}
                </span>

                <button className="logout-btn" onClick={handleLogout}>
                    <svg className="icon-logout" viewBox="0 0 24 24" fill="white">
                        <path d="M17 7l-1.41 1.41L18.17 11H8v2h10.17l-2.58 2.59L17 17l5-5-5-5zM4 5h8V3H4c-1.1 0-2 .9-2 2v14c0 1.1.9 2 2 2h8v-2H4V5z" />
                    </svg>
                    Cerrar Sesión
                </button>
            </div>
        </header>
    );
}