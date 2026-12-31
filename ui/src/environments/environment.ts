
import packageJson from '../../package.json';
export const environment = {
    production: true,
    websocketURL: "ws://" + window.location.hostname + ":81/event",
    version: packageJson.version
};
