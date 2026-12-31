import {Component} from '@angular/core';
import {MatFormFieldModule} from '@angular/material/form-field';
import {MatIconModule} from '@angular/material/icon';
import {MatInputModule} from '@angular/material/input';
import {MatButtonModule} from '@angular/material/button';
import {
  FormsModule,
  ReactiveFormsModule
} from '@angular/forms';
import {
  Info,
  Settings, SettingsService
} from "./settings.service";
import {MatOption, MatSelect} from "@angular/material/select";
import {MatDivider} from "@angular/material/divider";
import {
  MatList,
  MatListItem,
  MatListItemIcon,
  MatListItemLine,
  MatListItemMeta,
  MatListItemTitle
} from "@angular/material/list";
import {environment} from "../../environments/environment";
import packageJson from '../../../package.json';
import {
  MatAccordion,
  MatExpansionPanel,
  MatExpansionPanelDescription,
  MatExpansionPanelTitle,
  MatExpansionPanelHeader
} from "@angular/material/expansion";
import {NgForOf, NgIf, PercentPipe} from "@angular/common";
import {MatSlideToggle} from "@angular/material/slide-toggle";
import {MatSlider, MatSliderThumb} from "@angular/material/slider";
import {MenuService} from "../menu/menu.service";
import {MemSizePipe, MemUsagePipe, RSSIPipe} from "../utils/pipes";
import {RouterLink} from "@angular/router";

@Component({
  selector: 'app-settings',
  standalone: true,
  imports: [
    MatFormFieldModule,
    MatInputModule,
    MatButtonModule,
    MatIconModule,
    FormsModule,
    ReactiveFormsModule,
    MatSelect,
    MatOption,
    MatDivider,
    MatList,
    MatListItem,
    MatListItemIcon,
    MatListItemTitle,
    MatAccordion,
    MatExpansionPanel,
    MatExpansionPanelTitle,
    MatExpansionPanelDescription,
    MatExpansionPanelHeader,
    PercentPipe,
    MatListItemLine,
    NgForOf,
    MatListItemMeta,
    MatSlideToggle,
    MatSlider,
    MatSliderThumb,
    NgIf,
    RSSIPipe,
    MemSizePipe,
    MemUsagePipe,
    RouterLink
  ],
  templateUrl: './settings.component.html',
  styleUrl: './settings.component.css'
})
export class SettingsComponent {
  get angularVersion(): any {
    return this._angularVersion;
  }

  get materialVersion(): any {
    return this._materialVersion;
  }

  get settings(): Settings | undefined {
    return this._settings;
  }

  get info(): Info | undefined {
    return this._info;
  }

  public static pageTitle = "Settings";
  public static icon = "settings";

  private _settings?: Settings;
  private _info?: Info;

  private _angularVersion = packageJson.dependencies["@angular/core"].replace("^", "");
  private _materialVersion = packageJson.dependencies["@angular/material"].replace("^", "");

  constructor(private menuService : MenuService, private settingsService : SettingsService) {
    this.menuService.initMain(SettingsComponent.pageTitle, SettingsComponent.icon, true,[]);
    this.settingsService.reed().subscribe(settings => {
      this._settings = settings;
    });
    this.settingsService.reedInfo().subscribe(info => this._info = info);
  }

  protected readonly environment = environment;
}
