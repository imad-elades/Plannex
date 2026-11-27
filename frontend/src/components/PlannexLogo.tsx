import React from "react";

export const PlannexLogo: React.FC<{ size?: number }> = ({ size = 32 }) => (
  <svg
    width={size}
    height={size}
    viewBox="0 0 40 40"
    fill="none"
    xmlns="http://www.w3.org/2000/svg"
    aria-hidden="true"
    style={{ flexShrink: 0, filter: "drop-shadow(0 2px 6px rgba(59, 91, 219, 0.28))" }}
  >
    <defs>
      <linearGradient id="plxBg" x1="2" y1="2" x2="38" y2="38" gradientUnits="userSpaceOnUse">
        <stop offset="0%" stopColor="#3B5BDB" />
        <stop offset="55%" stopColor="#4C6EF5" />
        <stop offset="100%" stopColor="#7048E8" />
      </linearGradient>
      <linearGradient id="plxAccent" x1="10" y1="12" x2="30" y2="30" gradientUnits="userSpaceOnUse">
        <stop offset="0%" stopColor="#FFFFFF" />
        <stop offset="100%" stopColor="#C5F6FA" />
      </linearGradient>
    </defs>
    <rect x="2" y="2" width="36" height="36" rx="10" fill="url(#plxBg)" />
    <rect x="2.5" y="2.5" width="35" height="35" rx="9.5" stroke="rgba(255,255,255,0.22)" />
    {/* Interlocking calendar & timetable grid blocks */}
    <rect x="9.5" y="10.5" width="9" height="6.5" rx="2" fill="url(#plxAccent)" opacity="0.95" />
    <rect x="21.5" y="10.5" width="9" height="6.5" rx="2" fill="#38D9A9" />
    <rect x="9.5" y="19.5" width="21" height="5" rx="2" fill="url(#plxAccent)" opacity="0.88" />
    <rect x="9.5" y="26.5" width="12.5" height="4.5" rx="2" fill="url(#plxAccent)" opacity="0.72" />
    <circle cx="27.5" cy="28.75" r="2.6" fill="#FFD43B" />
  </svg>
);
