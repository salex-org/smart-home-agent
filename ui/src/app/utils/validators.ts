import {AbstractControl, FormGroup, NG_VALIDATORS, ValidationErrors, ValidatorFn} from "@angular/forms";

export function MustMatch(one: AbstractControl, another: AbstractControl): ValidatorFn {
    return (group:AbstractControl): ValidationErrors | null => {
        if(!one || !another) {
            return null;
        }

        if(one.value !== another.value) {
            another.setErrors({ mustMatch: true });
        } else {
            another.setErrors(null);
        }

        return null;
    }
}