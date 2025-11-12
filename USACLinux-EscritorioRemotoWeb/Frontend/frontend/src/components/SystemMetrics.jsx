// SystemMetrics.jsx
import { useState, useEffect } from "react";
import { startMetricsPolling } from "../services/api";
import "../styles/SystemMetrics.css";

export default function SystemMetrics() {
    const [metrics, setMetrics] = useState({
        cpu: 0,
        ram: 0,
        ramUsed: 0,
        ramTotal: 0
    });

    useEffect(() => {
        const stopPolling = startMetricsPolling((data) => {
            console.log('[METRICS] Datos recibidos:', data);
            setMetrics({
                cpu: data.cpu || 0,
                ram: data.ram || 0,
                ramUsed: data.ramUsed || 0,
                ramTotal: data.ramTotal || 0
            });
        }, 2000);
        return () => stopPolling();
    }, []);

    const getColor = (value) => {
        if (value > 80) return "#ff4444";
        if (value > 60) return "#ff9800";
        return "#92dd95ff";
    };

    const formatRam = (used, total) => {
        if (total === 0) return "0.0 / 0.0 GB";
        const toGB = (bytes) => (bytes / 1024 / 1024 / 1024).toFixed(1);
        return `${toGB(used)} / ${toGB(total)} GB`;
    };

    return (
        <div className="system-metrics">
            <h3>Métricas del Sistema</h3>

            <div className="metrics-grid">
                {/* CPU */}
                <div className="metric-card">
                    <div className="metric-header">
                        <div className="metric-icon">
                            <svg viewBox="0 0 24 24">
                                <path d="M19 3H5c-1.1 0-2 .9-2 2v14c0 1.1.9 2 2 2h14c1.1 0 2-.9 2-2V5c0-1.1-.9-2-2-2zm0 16H5V5h14v14z" />
                                <circle cx="12" cy="12" r="4" fill="none" stroke="currentColor" strokeWidth="2" />
                            </svg>
                        </div>
                        <div className="metric-chart">
                            <svg viewBox="0 0 36 36" className="circular-chart" style={{ transform: 'rotate(-90deg)' }}>
                                <path className="circle-bg" d="M18 2.0845 a 15.9155 15.9155 0 0 1 0 31.831 a 15.9155 15.9155 0 0 1 0 -31.831" />
                                <path
                                    className="circle"
                                    strokeDasharray={`${metrics.cpu}, 100`}
                                    d="M18 2.0845 a 15.9155 15.9155 0 0 1 0 31.831 a 15.9155 15.9155 0 0 1 0 -31.831"
                                    style={{ stroke: getColor(metrics.cpu) }}
                                />
                            </svg>
                            <div className="percentage-overlay">{metrics.cpu}%</div>
                        </div>
                    </div>
                    <div className="metric-info">
                        <p className="metric-label">CPU</p>
                        <p className="metric-desc">Uso del procesador en tiempo real</p>
                        <p className="metric-details">
                            {metrics.cpu > 80 ? ' Carga alta' :
                                metrics.cpu > 60 ? ' Carga moderada' :
                                    '✓ Rendimiento óptimo'}
                        </p>
                    </div>
                </div>

                {/* RAM */}
                <div className="metric-card">
                    <div className="metric-header">
                        <div className="metric-icon">
                            <svg viewBox="0 0 24 24">
                                <rect x="3" y="4" width="18" height="16" rx="2" fill="none" stroke="currentColor" strokeWidth="2" />
                                <line x1="7" y1="8" x2="17" y2="8" stroke="currentColor" strokeWidth="2" />
                                <line x1="7" y1="12" x2="17" y2="12" stroke="currentColor" strokeWidth="2" />
                                <line x1="7" y1="16" x2="13" y2="16" stroke="currentColor" strokeWidth="2" />
                            </svg>
                        </div>
                        <div className="metric-chart">
                            <svg viewBox="0 0 36 36" className="circular-chart" style={{ transform: 'rotate(-90deg)' }}>
                                <path className="circle-bg" d="M18 2.0845 a 15.9155 15.9155 0 0 1 0 31.831 a 15.9155 15.9155 0 0 1 0 -31.831" />
                                <path
                                    className="circle"
                                    strokeDasharray={`${metrics.ram}, 100`}
                                    d="M18 2.0845 a 15.9155 15.9155 0 0 1 0 31.831 a 15.9155 15.9155 0 0 1 0 -31.831"
                                    style={{ stroke: getColor(metrics.ram) }}
                                />
                            </svg>
                            <div className="percentage-overlay">{metrics.ram}%</div>
                        </div>
                    </div>
                    <div className="metric-info">
                        <p className="metric-label">RAM</p>
                        <p className="metric-desc">Memoria en uso / Total disponible</p>
                        <p className="metric-details">
                            {formatRam(metrics.ramUsed, metrics.ramTotal)}
                        </p>
                    </div>
                </div>
            </div>
        </div>
    );
}