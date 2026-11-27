import React from "react";
import { HelpCircle } from "lucide-react";

interface HelpTipProps {
  text: string;
}

export const HelpTip: React.FC<HelpTipProps> = ({ text }) => (
  <span className="help-tip" tabIndex={0} aria-label={text}>
    <HelpCircle size={12} className="help-icon" />
    <span className="help-bubble" role="tooltip">{text}</span>
  </span>
);
