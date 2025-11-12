import Header from "./Header";
import SystemMetrics from "./SystemMetrics";
import ScreenViewer from "./ScreenViewer";
import "../styles/Dashboard.css";

export default function Dashboard({ role, onLogout }) {
  return (
    <div className="dashboard">
      <Header role={role} onLogout={onLogout} />

      <div className="dashboard-content">
        <div className="left-panel">
          <SystemMetrics />
        </div>

        <div className="center-panel-fullwidth">
          <ScreenViewer />
        </div>
      </div>
    </div>
  );
}